// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <cctype>

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"

namespace krol::game {

namespace {

// A color (red in the low byte) as the modern view's facts write it: "#rrggbb" in quotes, or "" for none.
std::string inkCode(uint32_t p) {
    if (!p) return std::string("\"\"");
    char code[16];
    std::snprintf(code, sizeof code, "\"#%02x%02x%02x\"", unsigned(p & 0xFF), unsigned(p >> 8 & 0xFF), unsigned(p >> 16 & 0xFF));
    return std::string(code);
}

// The ink of a line written in the game's numbered colors (games 16 to 18): the color its last <cN> before its first
// letter names, from the game's colors by number, as inkCode writes it ("" when it names none the game has).
std::string markedInk(const std::string& line, const std::map<uint32_t, std::array<uint32_t, 4>>& colors) {
    uint32_t number = 0;
    bool named = false;
    for (size_t i = 0; i < line.size() && line[i] == '<';) {
        const size_t end = line.find('>', i);
        if (end == std::string::npos) break;
        if (end > i + 2 && (line[i + 1] == 'c' || line[i + 1] == 'C')) {
            number = uint32_t(std::atoi(line.c_str() + i + 2));
            named = true;
        }
        i = end + 1;
    }
    const auto found = named ? colors.find(number) : colors.end();
    if (found == colors.end()) return std::string("\"\"");
    const uint32_t c = found->second[0];  // alpha, red, green, blue
    return inkCode(0xFF000000u | ((c >> 16) & 0xFF) | (c & 0xFF00) | ((c & 0xFF) << 16));
}

}  // namespace

// ── what the clients ask: presentation, interface facts, captions, places ───

void Engine::answerQuestion(int answer) {
    if (screen_now_ == Screen::Query && answer >= 0 && answer <= 2) answerQuery(answer);
}

Surface Engine::itemPicture(int16_t item) const {
    if (!itemIcons_ || item < 0 || size_t(item) >= boot_.items.size()) return Surface();
    const Rect& icon = boot_.items[size_t(item)].icon;
    Surface out(icon.width(), icon.height());
    blit(out, 0, 0, *itemIcons_, icon, out.bounds());
    return out;
}

#ifdef KROL_TEST_TOOLS
// The whole pointer table on one sheet (a test aid): a tile per kind, the game's own kinds first (numbers in white)
// and then the items' (numbers in yellow, the item's number), each tile holding every look of the kind side by side,
// its number above, the shape's rectangle outlined in dark blue and its hot spot marked with a red dot.
Surface Engine::pointerSheet(int32_t cell) {
    const int32_t looks = int32_t(std::max<size_t>(boot_.pointerLooks, 1));
    const int32_t kinds = int32_t(boot_.pointerKinds);
    const int32_t rows = int32_t(boot_.pointerShapes.size()) / looks;
    const int32_t label = 14, tileW = looks * cell + 4, tileH = cell + label + 4;
    const int32_t across = std::max(1, 960 / tileW);
    Surface out(tileW * across, tileH * std::max((rows + across - 1) / across, 1));
    fill(out, out.bounds(), rgb(96, 96, 96));
    // Digits of three by five dots, each dot two pixels square.
    static const char* const kDigits[10] = {"111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001",
                                            "111100111001111", "111100111101111", "111001001010010", "111101111101111", "111101111001111"};
    const auto number = [&](int32_t x, int32_t y, int32_t n, uint32_t color) {
        const std::string text = std::to_string(n);
        for (size_t c = 0; c < text.size(); ++c) {
            const char* dots = kDigits[text[c] - '0'];
            for (int32_t d = 0; d < 15; ++d) {
                if (dots[d] == '1') fill(out, Rect{x + int32_t(c) * 8 + d % 3 * 2, y + d / 3 * 2, x + int32_t(c) * 8 + d % 3 * 2 + 2, y + d / 3 * 2 + 2}, color);
            }
        }
    };
    for (int32_t row = 0; row < rows; ++row) {
        const bool item = row >= kinds;
        const std::shared_ptr<const Surface>& picture = item ? itemPointerPicture_ : pointerPicture_;
        const int32_t tx = row % across * tileW, ty = row / across * tileH;
        number(tx + 2, ty + 2, item ? row - kinds : row, item ? rgb(255, 230, 0) : rgb(255, 255, 255));
        for (int32_t look = 0; look < looks; ++look) {
            const BootData::PointerShape& shape = boot_.pointerShapes[size_t(row * looks + look)];
            const Rect area{tx + 2 + look * cell, ty + label, tx + 2 + look * cell + cell, ty + label + cell};
            fill(out, Rect{area.left, area.top, area.right - 1, area.bottom - 1}, rgb(128, 128, 128));
            const int32_t x = area.left + (cell - shape.source.width()) / 2, y = area.top + (cell - shape.source.height()) / 2;
            const Rect box = Rect{x - 1, y - 1, x + shape.source.width() + 1, y + shape.source.height() + 1}.clipped(area);
            fill(out, box, rgb(20, 30, 90));
            fill(out, Rect{box.left + 1, box.top + 1, box.right - 1, box.bottom - 1}, rgb(128, 128, 128));
            if (picture) blit(out, x, y, *picture, shape.source, area);
            const int32_t hx = x + shape.hotX, hy = y + shape.hotY;
            fill(out, Rect{hx - 1, hy - 1, hx + 2, hy + 2}.clipped(area), rgb(255, 0, 0));
            log(std::string(item ? "pointer item " : "pointer kind ") + std::to_string(item ? row - kinds : row) + " look " + std::to_string(look) + ": " +
                std::to_string(shape.source.left) + "," + std::to_string(shape.source.top) + " " + std::to_string(shape.source.width()) + " by " +
                std::to_string(shape.source.height()) + ", point at " + std::to_string(shape.hotX) + "," + std::to_string(shape.hotY));
        }
    }
    return out;
}
#endif

namespace {

// A text as a JSON string.
std::string uiText(const std::string& text) {
    std::string out = "\"";
    for (unsigned char ch : text) {
        if (ch == '"' || ch == '\\') {
            out += '\\';
            out += char(ch);
        } else if (ch < 0x20 || ch >= 0x7f) {
            // The games' text is one byte to a character (Latin-1): written as an escape, it
            // is plain in any encoding.
            char code[8];
            std::snprintf(code, sizeof code, "\\u%04x", unsigned(ch));
            out += code;
        } else {
            out += char(ch);
        }
    }
    return out + "\"";
}

}  // namespace

std::string Engine::presentationFacts() const {
    const Rect v = shownViewport();
    std::string out = "{\"screen\":" + uiText(panelMenu_ ? std::string("menu") : screenName());
    out += ",\"view\":[" + std::to_string(v.left) + "," + std::to_string(v.top) + "," + std::to_string(v.right) + "," + std::to_string(v.bottom) + "]";
    out += ",\"bar\":[";
    bool first = true;
    if (panels_.loaded()) {
        for (const auto& [id, name] : panelBar()) {
            const ndui::Control* c = name.empty() ? nullptr : const_cast<ndui::Panels&>(panels_).control(name);
            const bool off = id == kMenuBarButton ? !gameMenuOpenable() : c && !c->enabled;
            const std::string role = id >= 20 ? lowerAscii(name.substr(4)) : "";
            out += std::string(first ? "" : ",") + "{\"id\":" + std::to_string(id) + ",\"off\":" + (off ? "true" : "false") +
                   ",\"news\":" + (c && c->flashing() ? "true" : "false") + ",\"role\":\"" + role + "\"}";
            first = false;
        }
    }
    for (const BarButton& button : boot_.buttons) {
        const uint8_t news = button.id == kPhoneButton ? phone_.news() : button.id < iconNews_.size() ? iconNews_[button.id] : 0;
        // (Help and the purse are named by role: their numbers differ from game to game, Help being the fifth
        // button where there is no purse and the sixth where there is.)
        const char* role = button.id == boot_.helpButton ? "help" : button.id == boot_.purseButton ? "purse" : "";
        // (Off too while the pointer is held to a conversation's pop-up: see pressBarButton. The menu: see
        // gameMenuOpenable.)
        Rect held;
        const bool off = button.id == kMenuBarButton ? !gameMenuOpenable() : barIconOff(button.id) || popupPointerHold(held);
        out += std::string(first ? "" : ",") + "{\"id\":" + std::to_string(button.id) + ",\"off\":" + (off ? "true" : "false") +
               ",\"news\":" + (news ? "true" : "false") + ",\"role\":\"" + role + "\"}";
        first = false;
    }
    out += "],\"items\":[";
    for (size_t i = 0; i < itemOrder_.size(); ++i) out += (i ? "," : "") + std::to_string(itemOrder_[i]);
    out += "],\"held\":" + std::to_string(heldItem_);
    out += ",\"text\":" + uiText(caption_);
    out += std::string(",\"kind\":\"") + (textKind_ == TextKind::Spoken ? "spoken" : textKind_ == TextKind::Conversation ? "conversation" : "notice") + "\"";
    // (The colors the words are written in, for the modern view to write them in the nearest of its own: the
    // fonts' first colors, see Fonts::ink.)
    const auto ink = inkCode;
    // (Game 16 writes in typefaces, each line in the game's numbered color its marks name: the last <cN> before
    // its first letter, as its panels draw it.)
    const auto markInk = [&](const std::string& line) { return markedInk(line, panelColors_); };
    const std::string replyInk = fonts_.count() ? ink(fonts_.ink(std::min<size_t>(kChoiceFont, fonts_.count() - 1))) : "\"\"";
    if (panels_.loaded()) out += ",\"ink\":" + markInk(caption_);
    else out += ",\"ink\":" + (fonts_.count() ? ink(fonts_.ink(std::min<size_t>(kTextFont, fonts_.count() - 1))) : std::string("\"\""));
    out += ",\"replyInks\":[";
    for (size_t i = 0; i < choices_.size(); ++i) out += (i ? "," : "") + (panels_.loaded() ? markInk(choices_[i]) : replyInk);
    out += "],\"replies\":[";
    for (size_t i = 0; i < choices_.size(); ++i) out += (i ? "," : "") + uiText(choices_[i]);
    out += "],\"question\":" + std::to_string(screen_now_ == Screen::Query ? queryFor_ : -1);
    out += std::string(",\"puzzle\":") + (hasPuzzle() ? "true" : "false");
    out += ",\"frames\":" + std::to_string(background_ ? background_->frameCount() : 0);
    out += ",\"places\":[" + placesNow() + "]";
    if (settingsAsked_) out += ",\"wants\":\"settings\"";
    if (screen_now_ == Screen::Menu || panelMenu_) {
        const auto yes = [](bool b) { return b ? "true" : "false"; };
        out += std::string(",\"menu\":{\"continue\":") + yes(gameUnderWay_) + ",\"second\":" + yes(!secondChance_.empty()) + ",\"more\":" +
               yes(menuButtonWorks(kMenuMore)) + ",\"credits\":" + yes(menuButtonWorks(kMenuCredits)) + ",\"help\":" + yes(menuButtonWorks(kMenuHelp)) +
               ",\"unsaved\":" + yes(unsaved_ && gameUnderWay_) + ",\"saves\":[";
        const std::vector<std::string> names = savedNames();
        for (size_t i = 0; i < names.size(); ++i) out += (i ? "," : "") + uiText(names[i]);
        out += "]}";
    }
    // The variant of the platform's icons for the character played, where the game gives its characters their own.
    if (size_t(player_) < iconVariants_.size() && !iconVariants_[size_t(player_)].empty()) out += ",\"variant\":" + uiText(iconVariants_[size_t(player_)]);
    // The look of the controls for the character played, where the game gives its characters their own (a name the
    // platform knows by itself, such as "wood"; none for the game's own).
    if (size_t(player_) < iconThemes_.size() && !iconThemes_[size_t(player_)].empty()) out += ",\"theme\":" + uiText(iconThemes_[size_t(player_)]);
    // The money: the amount as the game writes it, the currency, the bar's button for it where pressing one does
    // something (none here: the purse only shows the money), and whether the game shows it now (see moneyShown).
    if (moneyResource_ >= 0 && size_t(moneyResource_) < boot_.resources.size()) {
        out += ",\"money\":{\"amount\":" + uiText(amountText(resource(size_t(moneyResource_)), boot_.resources[size_t(moneyResource_)].decimals)) +
               ",\"currency\":" + uiText(moneyCurrency_) + ",\"icon\":" + uiText(moneyIcon_) + ",\"button\":-1,\"shown\":" +
               (moneyShown() ? "true" : "false") + "}";
    }
    out += ",\"ui\":[" + uiFacts() + "]";
    // The words up now, in the form every engine shares (captionFacts; docs/modern-ui-interface.md, "Captions").
    out += ",\"captions\":[" + captionFacts() + "]";
    // The title's awards as recorded (AwardBook; docs/modern-ui-interface.md, "Awards"), for any client to list.
    out += ",\"awards\":" + awards_.json();
    // The form the original writes its award pictures in, for a client to name the award pictures setting's faithful
    // value by ("JPEG" or "BMP"; "" where the original writes none). See keepScreenPicture.
    out += ",\"awardForm\":" + uiText(awardOriginalFormName());
    out += pointerNow();
    out += std::string(",\"typing\":") + (keyboardWanted_ ? "true" : "false");
    out += std::string(",\"space\":") + (spaceWanted_ ? "true" : "false");
    // The look of the modern view's controls, where the game has one other than round controls on blue (DD-026).
    if (has(Feature::controlsSquareOnBlack)) out += ",\"controls\":\"squareOnBlack\"";
    else if (has(Feature::controlsVioletOnPlum)) out += ",\"controls\":\"violetOnPlum\"";
    out += "}";
    return out;
}

// ---- The modern view's interface elements (DD-036) ----
// Every static element of the game's interface (its bar's and frame's buttons, its dialogs, its counters) is reported
// in one vocabulary of roles shared by every engine, chunk and script alike, so that the modern view hooks into each by
// its role and knows nothing of any one game (docs/modern-ui-interface.md). Each element's state is the emulated game's
// own: shown and enabled as the original shows and enables it, open while what it opens is up.
namespace {
// The role of an interface name of the game's own: a panel's button less its "Show" or "Hide", or a dialog's panel less
// its "Dialog"; "" for what is not a static element (a conversation's box, a puzzle's own panel, a heading). Some go by
// (Each as its game uses it: game 16's time panel's clock reads the time of day; game 18's paper doll shows the costume
// worn; game 18's PDA is the phone its contact calls and messages Nancy on, and tracks with; game 18's coin purse reads
// the money. The script games' share KrolBoot.uiRoles in lua/prelude/83_modern_view_elements.lua.)
std::string uiRoleOfName(std::string what) {
    what = lowerAscii(what);
    if (what.rfind("show", 0) == 0 || what.rfind("hide", 0) == 0) what = what.substr(4);
    for (const char* tail : {"dialog", "container", "btn", "button"}) {
        const std::string t = tail;
        if (what.size() > t.size() && what.compare(what.size() - t.size(), t.size(), t) == 0) what.resize(what.size() - t.size());
    }
    static const std::pair<const char*, const char*> kRoles[] = {
        {"inv", "inventory"}, {"inventory", "inventory"}, {"journal", "journal"}, {"scrapbook", "journal"}, {"notes", "journal"},
        {"tasklist", "tasks"}, {"expandedgoal", "tasks"}, {"cellphone", "phone"}, {"walkies", "phone"}, {"gps", "map"},
        {"map", "map"}, {"penny", "money"}, {"purse", "money"}, {"coinpurse", "money"}, {"options", "options"}, {"save", "save"},
        {"load", "load"}, {"quitgame", "quit"}, {"exitquery", "query"}, {"savequery", "query"}, {"saveoverwrite", "query"},
        {"quitmenu", "query"}, {"mainmenu", "menu"}, {"mainmenupuz", "menu"}, {"mainmenuarcade", "menu"}, {"help", "help"},
        {"expandedhints", "hint"}, {"expandedhints2", "hint"}, {"expandedhints3", "hint"}, {"cheat", "cheat"},
        {"console", "debug"}, {"watch", "debug"}, {"time", "clock"}, {"clock", "clock"}, {"paperdoll", "wardrobe"},
        {"whistle", "tool"}, {"guava", "tool"}, {"sailingmanual", "manual"}, {"pda", "phone"},
    };
    for (const auto& [name, role] : kRoles) {
        if (what == name) return role;
    }
    return "";
}

struct UiElement {
    std::string role, kind = "button";
    int32_t action = -1;
    bool shown = true, enabled = true, open = false, news = false;
    std::string page, icon, value, currency;
};

std::string uiJson(const UiElement& e) {
    const auto yes = [](bool b) { return b ? "true" : "false"; };
    return "{\"role\":" + uiText(e.role) + ",\"kind\":" + uiText(e.kind) + ",\"action\":" + std::to_string(e.action) + ",\"shown\":" + yes(e.shown) +
           ",\"enabled\":" + yes(e.enabled) + ",\"open\":" + yes(e.open) + ",\"news\":" + yes(e.news) + ",\"page\":" + uiText(e.page) +
           ",\"icon\":" + uiText(e.icon) + ",\"value\":" + uiText(e.value) + ",\"currency\":" + uiText(e.currency) + "}";
}
}  // namespace

// Whether the game shows its money now: games 12 to 15 show it on their purse, so only while the character played has
// one on the bar and the purse writes the amount (games 12 and 13: a resource with decimals; 14 and 15: decimals not
// below 0, as the purse's drawing has it, see renderInterface).
bool Engine::moneyShown() const {
    if (moneyResource_ < 0 || size_t(moneyResource_) >= boot_.resources.size() || boot_.purseButton < 0) return false;
    bool purse = false;
    for (const BarButton& b : boot_.buttons) purse = purse || int32_t(b.id) == boot_.purseButton;
    if (!purse) return false;
    const BootData::Resource& money = boot_.resources[size_t(moneyResource_)];
    return form<PurseForm>(Layout::purseForm) != PurseForm::none ? int16_t(money.decimals) >= 0 : money.decimals != 0;
}

// ---- Whether the game's menu can be opened now (DD-034) ----
// The classic view's way into the game's menu, followed as a click on it is taken (tick, handlePointer): never while
// a screen, a sheet, the cheat menu, the map or a fade is up, a scene is loading or the start-up screens run.
// Game V01 and games 1 to 9: the frame's menu button, as framePress takes it (no conversation, no press under way,
// games 1 to 9 no secondary film, games 3 to 9 nothing that has left the pointer's step out). Games 10 to 15: the bar's menu button, unless a film has left the pointer's step
// out, the fade of games 11 to 15 runs, a record holds the pointer or a press, the inventory pop-up is up, the pointer
// is held to the conversation pop-up, the text pop-up covers the button whole, game 10's framed text box raises the
// bar, or the button is switched off. Games 16 to 18: the panels' save button (with none, their load, options or quit
// button) shown and enabled on a panel shown and taking input, a press at its middle reaching it as the panels pass a
// press down (Panels::pressReaches), unless the fade blinds the panels or a record holds the pointer or a press.
bool Engine::gameMenuOpenable() const {
    if (launcherOpen_ || startupActive_ || panelMenu_ || screen_now_ != Screen::Game || loading_) return false;
    if (sheetOpen_ || devSheetOpen_ || cheatOpen_ || windowDisabled_ || mapOpen_ || mapAsked_) return false;
    if (effect_.phase == Effect::kFading || effect_.phase == Effect::kHolding) return false;
    if (boot_.buttons.empty() && !panels_.loaded()) {
        if (!hasFrameButtons() || boot_.frameMenu.empty()) return false;
        return framePressed_ < 0 && talking_ == nullptr && !(secondaryFilmUp_ && has(Feature::secondaryFilmButtonsOff)) && !filmPointerOffNow();
    }
    if (filmPointerOffNow()) return false;
    if (has(Feature::fadeDropsClicks) && effect_.phase != Effect::kNone) return false;
    if (dragging_ || pointerHeldByRecord()) return false;
    if (panels_.loaded()) {
        if (colorFade_.blind) return false;
        for (const char* role : {"save", "load", "options", "quit"}) {
            bool found = false;
            for (const ndui::Panel& p : panels_.all()) {
                for (const ndui::Control& c : p.children) {
                    if ((c.kind != ndui::Kind::Button && c.kind != ndui::Kind::InvButton) || uiRoleOfName(c.name) != role) continue;
                    found = true;
                    if (c.visible && c.enabled && p.visible() && p.input && panels_.pressReaches(c.name)) return true;
                }
            }
            if (found) return false;
        }
        return true;
    }
    const BarButton* menu = nullptr;
    for (const BarButton& b : boot_.buttons) {
        if (b.id == kMenuBarButton) menu = &b;
    }
    if (!menu || menu->area.empty()) return false;
    Rect held;
    if (inventoryOpen_ || popupPointerHold(held)) return false;
    Rect box;
    const Rect& a = menu->area;
    if (classicTextPopup(box) && box.contains(a.left, a.top) && box.contains(a.right - 1, a.bottom - 1)) return false;
    if (framedBoxUp()) return false;
    return !barIconOff(kMenuBarButton);
}

// The classic view's text pop-up: in the classic view as last drawn; in the modern view, which draws none, as
// renderText and renderTextBox would draw it now.
bool Engine::classicTextPopup(Rect& place) const {
    if (!modern()) {
        place = textBoxPlace_;
        return textBoxUp_;
    }
    if (panels_.loaded() || fonts_.count() == 0) return false;
    if (boot_.frameTextBox.read && (has(Feature::captionOnlyInFrameTextBox) || textKind_ == TextKind::Conversation || caption_.empty())) return false;
    if (boot_.conversationBox.image.empty() && boot_.captionBox.image.empty()) return false;
    const bool conversing = has(Feature::conversationPopupPerRecord)
                                ? conversationRecordRunning()
                                : talking_ != nullptr || std::any_of(records_.begin(), records_.end(), [](const std::unique_ptr<Record>& r) {
                                      return r->isConversation() && !r->done;
                                  });
    if (caption_.empty() && choices_.empty() && !conversing) return false;
    const bool talk = textKind_ == TextKind::Conversation || !choices_.empty() || conversing;
    const BootData::TextBox* box = nullptr;
    if (!talk && captionPlace_ == CaptionPlace::TallBar && !boot_.raisedTaskBar.empty() && !boot_.captionBox.image.empty()) {
        box = &boot_.captionBox;
    } else if (!talk && captionPlace_ == CaptionPlace::Framed && boot_.framedWidth > 0 && boot_.framedHeight > 0) {
        return false;
    } else if (!talk) {
        const size_t font = std::min<size_t>(textFont(), fonts_.count() - 1);
        const bool usesConversationPen = has(Feature::conversationPen);
        const Rect& strip = boot_.captionArea;
        const int32_t left = usesConversationPen ? boot_.textbox.left + boot_.conversationLeft : strip.left + boot_.captionLeft;
        const int32_t width =
            usesConversationPen ? std::max(boot_.pageRight - boot_.conversationRightRoom - boot_.conversationLeft - 1, 1) : strip.right - left;
        const bool strip2 = captionPlace_ == CaptionPlace::Strip ||
                            (captionPlace_ == CaptionPlace::ByLength && fonts_.wrap(font, caption_, width).size() <= 2);
        if (strip2 || boot_.captionBox.image.empty()) return false;
    }
    if (!box) {
        box = talk && !boot_.conversationBox.image.empty() ? &boot_.conversationBox
              : !boot_.captionBox.image.empty()            ? &boot_.captionBox
                                                           : &boot_.conversationBox;
    }
    place = Rect{box->place.left, box->place.top, box->place.left + box->source.width(), box->place.top + box->source.height()};
    return true;
}

std::string Engine::uiFacts() const {
    std::vector<UiElement> out;
    const bool playing = screen_now_ == Screen::Game && !loading_;
    // The bar of games 10 to 15 (its TASK chunk): each button by its number, Help and the purse by the summary's.
    Rect held;
    const bool heldOff = popupPointerHold(held);
    for (const BarButton& b : boot_.buttons) {
        UiElement e;
        e.role = b.id == kMenuBarButton ? "menu" : b.id == kInventoryButton ? "inventory" : b.id == kNotebookButton ? "journal"
                 : b.id == kPhoneButton ? "phone" : b.id == boot_.helpButton ? "help" : int32_t(b.id) == boot_.purseButton ? "money" : "other";
        e.action = int32_t(b.id);
        e.enabled = b.id == kMenuBarButton ? gameMenuOpenable() : !barIconOff(b.id) && !heldOff;
        // (Games 10 to 15: the bar takes no click while the inventory pop-up is up, see pressBarButton; the
        // inventory's own button, shown open, stays the modern view's way to close the pop-up, closeInventoryPopup.)
        if (has(Feature::popupTakesClicks) && inventoryOpen_ && b.id != kInventoryButton) {
            e.enabled = false;
        }
        e.news = (b.id == kPhoneButton ? phone_.news() : b.id < iconNews_.size() ? iconNews_[b.id] : 0) != 0;
        e.open = (b.id == kInventoryButton && inventoryOpen_) || (b.id == kNotebookButton && screen_now_ == Screen::Notebook) ||
                 (b.id == kPhoneButton && screen_now_ == Screen::Phone) || (b.id == kMenuBarButton && screen_now_ == Screen::Menu) ||
                 (b.id == boot_.helpButton && screen_now_ == Screen::Help);
        if (e.role == "money") e.icon = moneyIcon_;
        out.push_back(e);
    }
    // The frame's own buttons of game V01 and games 1 to 9: Menu and Help (as framePress takes them: not while a
    // conversation or, games 1 to 9, a secondary film runs), the map's button (game 1 and game V01, while
    // mapButtonLive says it is hot) and the clock's (game 2 and game V01).
    if (boot_.buttons.empty() && hasFrameButtons() && !boot_.frameMenu.empty()) {
        const bool frameLive = playing && talking_ == nullptr && framePressed_ < 0 && !(secondaryFilmUp_ && has(Feature::secondaryFilmButtonsOff));
        out.push_back({"menu", "button", int32_t(kMenuBarButton), true, gameMenuOpenable(), screen_now_ == Screen::Menu});
        if (!boot_.frameHelp.empty()) out.push_back({"help", "button", int32_t(kUiFrameHelp), true, frameLive, screen_now_ == Screen::Help});
        if (has(Feature::overheadMap)) out.push_back({"map", "button", int32_t(kUiMap), true, playing && mapButtonLive(), mapOpen_});
        if ((has(Feature::clickingFrameClock) && boot_.clockChunk.size() >= 774) || (has(Feature::bootSummaryWithPalette) && boot_.clockChunk.size() >= 694)) {
            out.push_back({"clock", "button", int32_t(kUiClock), true, playing && clockButtonLive(), frameClock_.shown});
        }
    }
    // Games 1 to 9's inventory box, always on the frame: its action puts away the item in hand.
    if (boot_.frameInventory.read && has(Feature::inventoryBox)) out.push_back({"inventory", "bar", int32_t(kInventoryButton), true, playing});
    // Games 16 to 18: every "Show"/"Hide" button of the panels, by what it shows; open while its "Hide" twin is the
    // one shown. The menu is the bar's way into the platform's own, always there with the bar, enabled while the
    // panels' own save button would take a click (gameMenuOpenable).
    if (panels_.loaded()) {
        ndui::Panels& panels = const_cast<ndui::Panels&>(panels_);
        const std::vector<PanelButton> buttons = panelButtons();
        if (!panelBar().empty()) out.push_back({"menu", "button", int32_t(kMenuBarButton), true, gameMenuOpenable(), panelMenu_});
        std::set<uint32_t> done;
        for (const PanelButton& b : buttons) {
            if (done.count(b.id)) continue;
            UiElement e;
            e.role = uiRoleOfName(b.what);
            if (e.role.empty()) e.role = "other";
            e.action = int32_t(b.id);
            e.shown = false;
            e.enabled = false;
            // (The game's own name for a button of its own, or for one whose role it shares with the ordinary one: game
            // 18's PDA beside its phone.)
            e.icon = e.role == "other" || e.role == "tool" || e.role == "manual" || b.what == "pda" ? b.what : "";
            for (const PanelButton& twin : buttons) {
                if (twin.id != b.id) continue;
                ndui::Panel* in = nullptr;
                const ndui::Control* c = panels.control(twin.name, &in);
                if (!c || !c->visible || !(in && in->visible())) continue;
                e.shown = true;
                e.enabled = c->enabled && in->input;
                e.open = e.open || twin.name.rfind("Hide", 0) == 0;
                // (Game 18: a button flashing, as its records make the PDA's when a new message comes, is its news.)
                e.news = e.news || c->flashing();
            }
            done.insert(b.id);
            out.push_back(e);
        }
        // Its read-outs (a variable text) of the time of day or the money, as counters: game 16's time panel's clock
        // (the time as the panel writes it) and game 18's coin purse (the game value it shows; its currency the
        // package's name for the game's own, shown while the purse is). A panel that holds one is a strip of the frame,
        // not a dialog.
        std::set<std::string> strips;
        for (const ndui::Panel& p : panels_.all()) {
            for (const ndui::Control& c : p.children) {
                if (c.kind != ndui::Kind::VarStatic) continue;
                UiElement e{uiRoleOfName(c.name), "counter"};
                if (e.role.empty()) e.role = uiRoleOfName(p.name());
                if (e.role != "clock" && e.role != "money") continue;
                e.shown = c.visible && p.visible();
                e.value = panelShownText(c);
                if (e.role == "money") {
                    e.currency = moneyCurrency_;
                    e.icon = moneyIcon_;
                }
                strips.insert(p.name());
                out.push_back(e);
            }
        }
        // Its dialogs, by their panels' names: open while shown.
        for (const ndui::Panel& p : panels_.all()) {
            const std::string& name = p.name();
            if (name.size() <= 6 || lowerAscii(name.substr(name.size() - 6)) != "dialog" || strips.count(name)) continue;
            UiElement e;
            e.role = uiRoleOfName(name);
            if (e.role.empty() || e.role == "other") continue;
            e.kind = "dialog";
            e.open = p.visible();
            e.shown = e.open;
            out.push_back(e);
        }
    } else {
        // The other engines' dialogs are screens of their own, or the inventory's box.
        const auto dialog = [&](const char* role, bool open, const std::string& page = "") {
            UiElement e;
            e.role = role;
            e.kind = "dialog";
            e.open = e.shown = open;
            e.page = page;
            out.push_back(e);
        };
        // (The inventory pop-up, while the game has it up, with the action that closes it as its own close control
        // does: the modern view then shows the game's pop-up as its inventory, its taps the pop-up's
        // clicks through takeItem.)
        if (!boot_.buttons.empty()) {
            dialog("inventory", inventoryOpen_);
            if (inventoryOpen_) out.back().action = int32_t(kUiCloseInventory);
        }
        dialog("journal", screen_now_ == Screen::Notebook);
        if (phoneBuilt_ && !boot_.buttons.empty()) dialog("phone", screen_now_ == Screen::Phone);
        dialog("saves", screen_now_ == Screen::LoadSave);
        dialog("options", screen_now_ == Screen::Setup);
        if (has(Feature::overheadMap)) dialog("map", mapOpen_);
        if (has(Feature::frameClockAsDialog)) dialog("clock", frameClock_.shown);
    }
    {
        UiElement menu{"menu", "dialog"};
        menu.open = menu.shown = screen_now_ == Screen::Menu || panelMenu_;
        out.push_back(menu);
        UiElement help{"help", "dialog"};
        help.open = help.shown = screen_now_ == Screen::Help;
        out.push_back(help);
        UiElement query{"query", "dialog"};
        query.open = query.shown = screen_now_ == Screen::Query;
        if (query.open) query.page = std::to_string(queryFor_);
        out.push_back(query);
        if (hasCheatMenu() || devSheetOpen_) {
            UiElement cheat{"cheat", "dialog"};
            cheat.open = cheat.shown = cheatOpen_ || devSheetOpen_;
            out.push_back(cheat);
        }
    }
    // The money, as a counter: its amount as the game writes it, its currency (the package's name for the game's own),
    // its icon (the package's), shown only while the game shows it (moneyShown).
    if (moneyResource_ >= 0 && size_t(moneyResource_) < boot_.resources.size()) {
        UiElement e{"money", "counter"};
        e.shown = moneyShown();
        e.value = amountText(resource(size_t(moneyResource_)), boot_.resources[size_t(moneyResource_)].decimals);
        e.currency = moneyCurrency_;
        e.icon = moneyIcon_;
        out.push_back(e);
    }
    std::string text;
    for (size_t i = 0; i < out.size(); ++i) text += (i ? "," : "") + uiJson(out[i]);
    return text;
}

// ---- The modern view's captions (DD-036) ----
// Every word the game shows (a caption of something said or sounded, a conversation's line, a call's, a note, the
// replies on offer) is reported in one form shared by every engine, chunk and script alike
// (docs/modern-ui-interface.md, "Captions"), so that the modern view draws each in its own caption style and knows
// nothing of any one game. What is reported is the emulated game's own text, up and down as the original puts
// it up and takes it down.
// - kind: a caption of words said ("spoken") or of another sound ("sound"), sorted first by its words, as the games
//   write them (captionSortOfWords): words wholly between the games' double stars ("** A Long, Faint Howl **") tell
//   of a sound, any words outside them are said; words with no letters fall back to the sound's channel (a channel
//   of the music or the effects, as the package names the channels' kinds, "sound"; a voice's or none, "spoken"); a
//   conversation's line ("conversation"; "phone" while the game's phone is up); a note, text only ("note"); a reply on
//   offer ("reply"). (The sorting is the modern view's own, docs/modern-ui-interface.md, "Captions".)
// - gated: the game's own closed-captioning setting takes it away when off (as the originals do: words said and a
//   conversation's line, not a note, the replies or words a game writes whatever the setting); the modern view's own
//   captions setting stands for the game's (DD-017).
// - until: "sound" (up while its sound plays, then for ms), "time" (for ms more), "kept" (until the game takes it down
//   or puts up other words), "pick" (a reply: until one is picked); ms -1 where no time is counted.
// - place: where the original writes it: "strip" (the bar's caption strip), "box" (the text pop-up over the bar, or
//   the frame's text box of games 1 to 9 and game V01), "conversation" (the conversation's own box), "bar" (game 13's
//   raised task bar), "framed" (game 10's framed box).
// - speaker: the name the original writes with the words; "" (no chunk game writes one apart from its words).

// A caption's sort by its words alone: 1 a sound (every letter between a pair of double stars), 0 words said (a letter
// outside them), -1 neither (no letters: the channel decides). The game's own marks (<...>) are passed over.
int Engine::captionSortOfWords(const std::string& text) {
    bool inside = false, starred = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '<') {
            const size_t end = text.find('>', i);
            if (end == std::string::npos) break;
            i = end;
        } else if (c == '*' && i + 1 < text.size() && text[i + 1] == '*') {
            inside = !inside;
            ++i;
        } else if (std::isalnum(static_cast<unsigned char>(c))) {
            if (!inside) return 0;
            starred = true;
        }
    }
    return starred ? 1 : -1;
}

std::string Engine::captionFacts() const {
    const auto yes = [](bool b) { return b ? "true" : "false"; };
    const auto ink = inkCode;
    // (Games 16 to 18: the line's color is the game's numbered color its last <cN> before its first letter names.)
    const auto markInk = [&](const std::string& line) { return markedInk(line, panelColors_); };
    const auto fontInk = [&](size_t font) { return fonts_.count() ? ink(fonts_.ink(std::min<size_t>(font, fonts_.count() - 1))) : std::string("\"\""); };
    // (The game's phone is up: its screen (games 10 to 15), or a phone's panel shown (games 16 to 18).)
    // (Games 10 to 15: a call's conversation runs in the scene the
    // phone puts up once its screen has gone, and the game marks that scene with the phone's word, set as the phone
    // puts it up and cleared as it is popped (phoneSceneUp_); while the word is set, the line is a call's.)
    bool phoneUp = screen_now_ == Screen::Phone || (has(Feature::phoneSceneWord) && phoneSceneUp_);
    if (panels_.loaded()) {
        for (const ndui::Panel& p : panels_.all()) {
            const std::string& name = p.name();
            if (p.visible() && name.size() > 6 && lowerAscii(name.substr(name.size() - 6)) == "dialog" && uiRoleOfName(name) == "phone") phoneUp = true;
        }
    }
    const auto entry = [&](const std::string& kind, const std::string& text, const std::string& inkText, bool gated, const std::string& until,
                           int64_t ms, const std::string& place, int32_t action) {
        return "{\"kind\":" + uiText(kind) + ",\"text\":" + uiText(text) + ",\"speaker\":\"\",\"ink\":" + inkText + ",\"shown\":true,\"gated\":" +
               yes(gated) + ",\"until\":" + uiText(until) + ",\"ms\":" + std::to_string(ms) + ",\"place\":" + uiText(place) +
               ",\"action\":" + std::to_string(action) + "}";
    };
    std::string out;
    const bool talk = textKind_ == TextKind::Conversation || !choices_.empty();
    if (!caption_.empty()) {
        std::string kind = textKind_ == TextKind::Conversation ? (phoneUp ? "phone" : "conversation") : textKind_ == TextKind::Notice ? "note" : "spoken";
        if (textKind_ == TextKind::Spoken) {
            // (By the words first, the channel's kind where they tell nothing; see captionSortOfWords.)
            const int byWords = captionSortOfWords(caption_);
            if (byWords == 1) {
                kind = "sound";
            } else if (byWords < 0 && captionChannel_ >= 0) {
                const Mixer::Kind sort = mixer_.kindOf(captionChannel_);
                if (sort == Mixer::kMusic || sort == Mixer::kEffects) kind = "sound";
            }
        }
        const bool gated = textKind_ != TextKind::Notice && !captionUngated_;
        std::string until = "time";
        int64_t ms = int64_t(captionMs_);
        if (captionLasting_) {
            until = "kept";
            ms = -1;
        } else if (captionChannel_ >= 0 && mixer_.playing(captionChannel_)) {
            until = "sound";
            if (has(Feature::captionEndsWithSound)) ms = 0;  // (game 13: taken down as its sound stops)
        }
        std::string place;
        if (panels_.loaded()) place = talk ? "conversation" : "strip";
        else if (boot_.buttons.empty()) place = "box";  // (the frame's text box: game V01, games 1 to 9)
        else if (captionPlace_ == CaptionPlace::TallBar) place = "bar";
        else if (captionPlace_ == CaptionPlace::Framed) place = "framed";
        else if (talk) place = "conversation";
        else place = captionInTextBox() ? "box" : "strip";
        const std::string inkText = panels_.loaded() ? markInk(caption_) : fontInk(kTextFont);
        out += entry(kind, caption_, inkText, gated, until, ms, place, -1);
    }
    for (size_t i = 0; i < choices_.size(); ++i) {
        const std::string inkText = panels_.loaded() ? markInk(choices_[i]) : fontInk(kChoiceFont);
        out += (out.empty() ? "" : ",") + entry("reply", choices_[i], inkText, false, "pick", -1, panels_.loaded() || !boot_.buttons.empty() ? "conversation" : "box",
                                                 int32_t(i));
    }
    return out;
}

bool Engine::sceneTalks(uint16_t scene) const {
    const auto known = sceneTalks_.find(scene);
    if (known != sceneTalks_.end()) return known->second;
    bool talks = false;
    try {
        const std::string name = "S" + std::to_string(scene);
        if (resources_.has(name)) {
            for (const Chunk& chunk : resources_.chunksWithIncludes(name)) {
                if (chunk.tag != "ACT" || chunk.data.size() < 0x32) continue;
                talks = talks || mechanicName(chunk.data[0x30]).rfind("conversation", 0) == 0;
            }
        }
    } catch (const std::exception&) {
    }
    return sceneTalks_[scene] = talks;
}

// The outline of the thing (or person) at a place in the scene as it is drawn now: traced round the pictures
// placed there if there are any, otherwise estimated from the scene's picture (see outline.h). Worked out once
// for each place and each set of pictures there, and kept.
Outline Engine::outlineOf(const Rect& place) const {
    const int32_t width = boot_.viewport.width(), height = boot_.viewport.height();
    std::string key = std::to_string(current_.scene) + "/" + std::to_string(current_.frame) + "/" + std::to_string(place.left) + "," +
                      std::to_string(place.top) + "," + std::to_string(place.right) + "," + std::to_string(place.bottom);
    const std::string placeKey = key;
    // The pictures placed in the scene that lie mostly within the place (a backdrop over half the scene is not one).
    std::vector<const Drawable*> within;
    for (const Drawable& d : drawables_) {
        if (!d.surface) continue;
        const Rect at{d.x, d.y, d.x + d.source.width(), d.y + d.source.height()};
        const Rect shared = at.clipped(place);
        if (shared.empty()) continue;
        const int64_t area = int64_t(at.width()) * at.height();
        if (area * 2 > int64_t(width) * height || int64_t(shared.width()) * shared.height() * 2 < area) continue;
        within.push_back(&d);
        key += "|" + std::to_string(reinterpret_cast<uintptr_t>(d.surface.get())) + ":" + std::to_string(d.source.left) + "," +
               std::to_string(d.source.top) + "@" + std::to_string(d.x) + "," + std::to_string(d.y);
    }
    const auto known = outlines_.find(key);
    if (known != outlines_.end()) return known->second;
    if (outlineWork_ <= 0) return Outline();  // not yet: the place's rectangle and the oval serve until it is
    // Where the pictures at a place keep changing (a clip playing there shows a new picture every frame), an
    // outline would be worked out afresh every frame, which is slow enough to hold the game up, and would not
    // hold still anyway: after three, the place keeps its rectangle and the oval.
    if (outlineTries_[placeKey] >= 3) return Outline();
    ++outlineTries_[placeKey];
    --outlineWork_;
    Outline found;
    if (!within.empty()) {
        Surface covered(width, height, 0);
        for (const Drawable* d : within) blit(covered, d->x, d->y, *d->surface, d->source, covered.bounds());
        found = spriteOutline(covered, place);
    }
    if (found.how == Outline::How::None) {
        Surface picture(width, height);
        if (!backgroundFrame_.pixels.empty()) blit(picture, 0, 0, backgroundFrame_, backgroundFrame_.bounds(), picture.bounds());
        for (const Drawable& d : drawables_) {
            if (d.surface && d.added < 0) blit(picture, d.x, d.y, *d.surface, d.source, picture.bounds());
        }
        found = estimateOutline(picture, place);
        // Where that took in the surroundings (it ran out to the rim of what was searched, or lies largely outside
        // the place), the closer way of looking is tried, and the surer of the two kept.
        if (found.how == Outline::How::Estimated && found.confidence < kOutlineSure && (found.measures[3] > 0.01f || found.measures[1] > 0.12f)) {
            const Outline closer = estimateOutline(picture, place, true);
            if (closer.how == Outline::How::Estimated && closer.confidence > found.confidence) found = closer;
        }
    }
    // The shape to touch: the outline, where it is trusted, kept from reaching far past the place (three tenths
    // of the place's smaller side, between 8 and 36 of the picture's dots), and only if what is left is not too
    // small to touch easily (the least size asked for, or the place's own size if that is smaller).
    if (found.how == Outline::How::Exact || (found.how == Outline::How::Estimated && found.confidence >= kOutlineSure)) {
        const int32_t spill = std::clamp(std::min(place.width(), place.height()) * 3 / 10, 8, 36);
        const Rect allowed = Rect{place.left - spill, place.top - spill, place.right + spill, place.bottom + spill}.clipped(Rect{0, 0, width, height});
        std::vector<std::pair<int32_t, int32_t>> target = withinRect(found.points, allowed);
        if (target.size() >= 3) {
            int32_t l = target[0].first, r = l, t = target[0].second, b = t;
            for (const auto& p : target) {
                l = std::min(l, p.first);
                r = std::max(r, p.first);
                t = std::min(t, p.second);
                b = std::max(b, p.second);
            }
            if (r - l + 1 >= std::min(leastTarget_, place.width()) && b - t + 1 >= std::min(leastTarget_, place.height())) found.target = std::move(target);
        }
    }
    if (outlines_.size() > 400) {
        outlines_.clear();
        outlineTries_.clear();
    }
    return outlines_[key] = found;
}

// Where a record's place is to be touched and marked: its own area, but for a way to move that the
// platform's captions cover (see setCoveredRows).
Rect Engine::placeArea(const Record& record) const {
    const Rect& area = record.hotspot;
    if (!modern() || coveredTop_ < 0 || coveredBottom_ <= coveredTop_ || !record.character().empty()) return area;
    bool overItem = false;
    if (!pointerMoves_.count(placeShape(record, false, overItem))) return area;
    const int32_t within = std::min(area.bottom, coveredBottom_) - std::max(area.top, coveredTop_);
    if (within * 2 <= area.height()) return area;
    const int32_t height = boot_.viewport.height();
    if (coveredTop_ + coveredBottom_ >= height) {
        const int32_t up = std::min(area.bottom - coveredTop_, area.top);  // (never off the top of the picture)
        return up > 0 ? area.moved(0, -up) : area;
    }
    const int32_t down = std::min(coveredBottom_ - area.top, height - area.bottom);
    return down > 0 ? area.moved(0, down) : area;
}

// Whether a touch at a point of the scene picture lands on a record's place. As the original has it, that is
// the place's rectangle. With shaped targets, a thing whose outline is trusted is touched on its outline.
bool Engine::touches(const Record& record, int32_t vx, int32_t vy) const {
    if (!record.hasHotspot) return false;
    bool overItem = false;
    if (!shapedTargets() || !record.character().empty() || pointerMoves_.count(placeShape(record, false, overItem)) || hasPuzzle()) return placeArea(record).contains(vx, vy);
    const Outline shape = shapeOf(record);
    if (shape.target.size() < 3) return record.hotspot.contains(vx, vy);
    return insideShape(shape.target, vx, vy);
}

// Whether a place is itself what is to be touched, so that no thing is to be looked for inside it: one of a
// set of like boxes laid edge to edge (the tiles of a board, the lines of a list), or a zone that spans most of
// the picture (the edge of a page, a door that fills the view).
bool Engine::isItsOwnTarget(const Record& record) const {
    const Rect& a = record.hotspot;
    if (a.width() * 10 >= boot_.viewport.width() * 9 || a.height() * 10 >= boot_.viewport.height() * 9) return true;
    for (const auto& other : records_) {
        if (other.get() == &record || !other->active || other->done || !other->hasHotspot) continue;
        const Rect& b = other->hotspot;
        // (Alike: the same along the side they share, and within a fifth of each other the other way.)
        if (std::abs(a.width() - b.width()) * 5 > a.width() || std::abs(a.height() - b.height()) * 5 > a.height()) continue;
        const bool beside = std::abs(a.top - b.top) <= 3 && std::abs(a.height() - b.height()) <= 3 && (std::abs(a.left - b.right) <= 4 || std::abs(b.left - a.right) <= 4);
        const bool above = std::abs(a.left - b.left) <= 3 && std::abs(a.width() - b.width()) <= 3 && (std::abs(a.top - b.bottom) <= 4 || std::abs(b.top - a.bottom) <= 4);
        if (beside || above) return true;
    }
    return false;
}

bool Engine::onDevice() const {
    for (const std::string& art : deviceArt_) {
        if (sceneArt_.find(art) != std::string::npos) return true;
    }
    return false;
}

// The outline for a record's place, or none where the place is itself the target.
Outline Engine::shapeOf(const Record& record) const {
    if (onDevice() || (record.character().empty() && isItsOwnTarget(record))) return Outline();
    return outlineOf(record.hotspot);
}

#ifdef KROL_TEST_TOOLS
std::vector<Engine::Outlined> Engine::outlinesNow() const {
    std::vector<Outlined> out;
    outlineWork_ = 1 << 20;  // (a test aid: all at once)
    outlineTries_.clear();
    if (screen_now_ != Screen::Game || hasPuzzle()) return out;
    for (const auto& r : records_) {
        bool overItem = false;
        if (!r->active || r->done || !r->hasHotspot || pointerMoves_.count(placeShape(*r, false, overItem))) continue;
        if (r->hotspot.width() <= 0 || r->hotspot.height() <= 0) continue;
        out.push_back({r->hotspot, !r->character().empty(), shapeOf(*r)});
    }
    return out;
}
#endif

// The pointer, for the modern presentation to draw in its own shapes while a mouse or the steering pad is in
// use: where it is in the scene picture, and what it is over, as a class every game shares (the package's `pointers`
// "classes" says which class each of a game's kinds is, in the names the script engines' prelude reports too): "go" (a
// way to move, with its way: forward, back, left, right, up, down, around, turn-left, turn-right, turn-up, turn-down,
// the four turn corners, or any), "talk", "touch" (operate, use or press), "look" (the glass; "over" when lit),
// "arrow" (nothing of the scene: a pop-up, the frame, or off the picture), "item" (an item in hand), "cant" (a hand
// that may not), "grab" (a hand holding), "rotate" (a puzzle's dial, way turn-right or turn-left), "nudge" (a puzzle's
// own arrows, with a way where they have one), "camera" (a viewfinder), "carry" (a puzzle's own shape), "busy" and
// "none" (no shape). (A package whose manifest has no pointer classes gets the reckoning that does without them.)
std::string Engine::pointerNow() const {
    if (!pointerShown_ || pointerX_ < 0 || pointerHeldByRecord()) return "";
    if (colorFade_.blind && screen_now_ == Screen::Game) return "";  // (see renderPointer)
    if (systemPointerScreen()) return "";  // (the engine draws its arrow there itself; see renderPointer)
    int32_t vx = 0, vy = 0;
    const bool inside = pointerInViewport(vx, vy);
    std::string shape = "arrow", way;
    bool over = false;
    if (screen_now_ == Screen::Game && inside) {
        const auto move = pointerMoves_.find(pointerKind_);
        over = pointerOver_ || (pointerTypeTable() && pointerKind_ == 1);  // (games 3 to 9: type 1 is the lit glass)
        // (Game V01, games 1 and 2: the edges' one turning look (see choosePointer); the modern view names the way
        // they turn, of the eight the strips ask.)
        const bool sets = has(Feature::oneEdgeTurnLook);
        const int edgeWay = sets && pointerPlayLook_ == 2 ? (filmWindow() ? turnWay() : vx < boot_.horizontalEdge ? 1 : 2) : 0;
        static const char* const kEdgeWays[9] = {"", "turn-left", "turn-right", "turn-up", "turn-down", "turn-up-left", "turn-up-right",
                                                 "turn-down-left", "turn-down-right"};
        if (edgeWay >= 1 && edgeWay <= 8) {
            shape = "go";
            way = kEdgeWays[edgeWay];
        } else if (pointerItem_ != -1) {
            shape = "item";
        } else if (pointerEdgeWay_ != 0) {
            shape = "go";
            way = pointerEdgeWay_ < 0 ? "turn-left" : "turn-right";
        } else if (!pointerClasses_.empty()) {
            // The kind's class: in the tables of sets (V01, games 1 and 2) set 0's look, every other set the arrow; in
            // games 3 to 9 the kind is set 0's type, the arrow past them; elsewhere the kind's own
            // look first, then the kind.
            std::string named;
            if (sets ? pointerKind_ != 0 : pointerTypeTable() && pointerKind_ == pointerArrow()) {
                named = "arrow";
            } else {
                const int32_t look = sets && pointerPlayLook_ >= 0 ? pointerPlayLook_ : over ? 1 : 0;
                const std::string kind = std::to_string(sets ? look : pointerKind_);
                auto found = sets ? pointerClasses_.end() : pointerClasses_.find(kind + "." + std::to_string(look));
                if (found == pointerClasses_.end()) found = pointerClasses_.find(kind);
                named = found != pointerClasses_.end() ? found->second : "none";
            }
            const size_t colon = named.find(':');
            shape = named.substr(0, colon);
            if (colon != std::string::npos) way = named.substr(colon + 1);
        } else if (edgeWay != 0) {
            shape = "look";
        } else if (turnPointer(pointerKind_) != 0) {
            shape = "go";
            way = turnPointer(pointerKind_) < 0 ? "turn-left" : "turn-right";
        } else if (move != pointerMoves_.end()) {
            shape = "go";
            way = move->second;
        } else if (talking_ != nullptr && !has(Feature::scenesAnswerDuringTalk)) {
            shape = "arrow";  // (see choosePointer: nothing in the scene answers during a conversation, but in 17)
        } else {
            shape = "look";
            for (const auto& r : records_) {
                if (!r->active || r->done || !touches(*r, vx, vy)) continue;
                if (!r->character().empty()) shape = "talk";
                break;
            }
        }
    }
    return ",\"pointer\":{\"x\":" + std::to_string(shownX(vx)) + ",\"y\":" + std::to_string(shownY(vy)) + ",\"shape\":\"" + shape + "\",\"way\":\"" + way +
           "\",\"over\":" + (over ? "true" : "false") + ",\"item\":" + std::to_string(pointerItem_) + "}";
}

// The places that can be touched in the scene now, for the modern presentation's marks, each with its kind:
// "go" (a way to move or turn, with its direction), "person" (a character's clip that can be clicked)
// or "thing" (anything else). Areas are in the scene picture's own coordinates. While a puzzle is up only the
// ways to move are given, so that nothing about a puzzle is marked; and nothing is while replies are offered.
std::string Engine::placesNow() const {
    std::string out;
    if (screen_now_ != Screen::Game || !choices_.empty() || loading_) return out;
    const auto add = [&](const char* kind, const std::string& way, const Rect& area, const std::string& more = "") {
        if (area.width() <= 0 || area.height() <= 0) return;
        out += std::string(out.empty() ? "" : ",") + "{\"kind\":\"" + kind + "\",\"way\":\"" + way + "\",\"area\":[" +
               std::to_string(shownX(area.left)) + "," + std::to_string(shownY(area.top)) + "," + std::to_string(shownX(area.right)) + "," +
               std::to_string(shownY(area.bottom)) + "]" + more + "}";
    };
    const bool puzzle = hasPuzzle();
    // People are marked with the question mark alone, as the game's own question-mark pointer marks them: a
    // place that lies mostly over a person is the person again, and is not given as a thing to shimmer.
    std::vector<Rect> people;
    for (const auto& r : records_) {
        if (r->active && !r->done && r->hasHotspot && !r->character().empty()) people.push_back(r->hotspot);
    }
    const auto overPerson = [&](const Rect& area) {
        for (const Rect& person : people) {
            const Rect shared = area.clipped(person);
            if (!shared.empty() && int64_t(shared.width()) * shared.height() * 2 >= int64_t(area.width()) * area.height()) return true;
        }
        return false;
    };
    const uint32_t frames = background_ ? background_->frameCount() : 0;
    const int32_t width = boot_.viewport.width(), height = boot_.viewport.height(), edge = boot_.horizontalEdge;
    if (frames > 1 && edge > 0 && !puzzle) {
        add("go", "turn-left", Rect{0, 0, edge, height});
        add("go", "turn-right", Rect{width - edge, 0, width, height});
    }
    for (const auto& r : records_) {
        if (!r->active || r->done || !r->hasHotspot) continue;
        bool overItem = false;
        const auto move = r->character().empty() ? pointerMoves_.find(placeShape(*r, false, overItem)) : pointerMoves_.end();
        if (move != pointerMoves_.end()) {
            add("go", move->second, placeArea(*r));
            continue;
        }
        if (puzzle) continue;
        if (!r->character().empty() ? false : onDevice()) continue;  // nothing on a device's face is marked
        if (r->character().empty() && overPerson(r->hotspot)) continue;
        // A thing's outline, for the shimmer to follow, where one was found surely enough; and for a person
        // whose clip could be traced, the top of it, which is where the head is.
        const bool person = !r->character().empty();
        const Outline shape = shapeOf(*r);
        std::string more;
        if (person) {
            if (shape.how == Outline::How::Exact && !shape.points.empty()) {
                int32_t top = shape.points[0].second;
                for (const auto& p : shape.points) top = std::min(top, p.second);
                int64_t sum = 0, count = 0;
                for (const auto& p : shape.points) {
                    if (p.second <= top + 3) {
                        sum += p.first;
                        ++count;
                    }
                }
                more = ",\"head\":[" + std::to_string(shownX(int32_t(sum / count))) + "," + std::to_string(shownY(top)) + "]";
            }
        } else if (shape.how == Outline::How::Exact || (shape.how == Outline::How::Estimated && shape.confidence >= kOutlineSure)) {
            // (With shaped targets the shimmer shows just what can be touched: the shape, or else the oval.)
            const auto& points = shapedTargets() ? shape.target : shape.points;
            if (points.size() >= 3) {
                more = ",\"outline\":[";
                for (size_t i = 0; i < points.size(); ++i) {
                    more += (i ? "," : "") + std::to_string(shownX(points[i].first)) + "," + std::to_string(shownY(points[i].second));
                }
                more += "]";
            }
        }
        add(person ? "person" : "thing", "", r->hotspot, more);
    }
    return out;
}

bool Engine::hasPuzzle() const {
    for (const std::unique_ptr<Record>& r : records_) {
        if (r->active && !r->done && puzzles_.count(mechanics_[r->type]) != 0) return true;
    }
    return false;
}

// ── captions and choices shown ───────────────────────────────────────────

void Engine::takeDownText(const std::string& text) {
    if (caption_.empty() || caption_ != text) return;
    caption_.clear();
    captionLasting_ = false;
    captionMs_ = 0;
}

void Engine::showText(TextKind kind, const std::string& text, bool lasting, bool uncaptioned) {
    // (In the modern presentation the platform's own captioning settings decide what shows: DD-017.)
    if (kind == TextKind::Spoken && !uncaptioned && !settings_.closedCaptions && !text.empty() && !modern()) return;
    // As the original: with closed captioning off, what is said in a conversation is not written
    // out either; the replies to choose from still are (they are not text of this kind).
    const bool unwritten = kind == TextKind::Conversation && !settings_.closedCaptions && !modern();
    textKind_ = kind;
    captionPlace_ = CaptionPlace::ByLength;
    captionTalkLayout_ = false;
    captionChannel_ = -1;
    captionUngated_ = uncaptioned;
    caption_ = unwritten ? std::string() : text;
    captionLasting_ = lasting;
    textScroll_ = 0;
    tallThumbAt_ = 0;
    // Long lines stay up longer.
    captionMs_ = kCaptionMs + uint32_t(text.size()) * 50;
    if (!caption_.empty()) log("caption: " + text);
    // (Games 3 to 9: words other than a conversation's are written on the text box on the frame by its other records'
    // writer, and stay there until other words or a scene load replace them.)
    if (has(Feature::captionsInFrameWindow) && kind != TextKind::Conversation && !caption_.empty()) writeFramePlainText(caption_);
}

void Engine::setChoices(std::vector<std::string> choices) {
    choices_ = std::move(choices);
    choiceAreas_.clear();
    pickedChoice_ = -1;
    textScroll_ = 0;
    tallThumbAt_ = 0;
    for (size_t i = 0; i < choices_.size(); ++i) log("choice " + std::to_string(i) + ": " + choices_[i]);
}

}  // namespace krol::game
