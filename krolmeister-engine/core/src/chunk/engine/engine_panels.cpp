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

// ── game 16's interface panels ──────────────────────────────────────────

// What a read-out of the panels shows now (game 16's clock, game 18's coin purse): its text as its drawing asks it
// of the game (see Panels::drawControl), for the modern view's counters.
std::string Engine::panelShownText(const ndui::Control& c) const {
    std::string text = c.text;
    if (!panelHost_) return text;
    for (const ndui::Action& a : c.actions) {
        if (a.cause != ndui::kOnDraw) continue;
        if (a.type == ndui::kAskText || a.type == ndui::kSet) text = panelHost_->panelText(a, c.name);
    }
    return text;
}

void Engine::loadPanels() {
    panelHost_ = std::make_unique<PanelHost>(*this);
    typefaces_.ansiPage(true);  // (games 16 to 18: see Typefaces::ansiPage)
    typefaces_.d3dxFonts(true);  // (games 16 to 18: see Typefaces::d3dxFonts)
    // (The whole picture is the panels' size from the start, before its first frame is drawn: the platform asks
    // the game's size as soon as it is started, and lays out its screen by it.)
    panelScreen_.resize(kPanelWidth, kPanelHeight);
    // The game's typefaces: each a name the panels use, the Windows face asked for, its height and weight (read in
    // the game's font file). The face is set in its stand-in (src/game/fonts.h); a face with none takes Verdana's.
    if (!boot_.fontFile.empty() && resources_.has(boot_.fontFile)) {
        for (const Chunk& chunk : parseChunks(resources_.data(boot_.fontFile))) {
            if (chunk.tag != "FONT") continue;
            In in(chunk.data);
            const uint32_t number = in.u32();
            const std::string name = in.name();
            const std::string face = lowerAscii(in.name());
            const uint32_t height = in.u32();
            const uint32_t weight = in.u32();
            // (Game 18: a byte after the weight, not 0 for a font the text size
            // scales.)
            const bool scales = has(Feature::panelFontScales) && in.remaining() >= 1 && in.u8() != 0;
            const PanelFont font{face + (weight >= 700 ? "-bold" : ""), double(height), scales, double(height)};
            numberedFonts_[number] = font;
            numberedFontWeights_[number] = weight;
            if (panelFonts_.count(name)) continue;
            panelFonts_[name] = font;
        }
        applyTextScale();
        // The text colors by number, as <cN> in a text asks for them: four each, by state (read in the font file).
        for (const Chunk& chunk : parseChunks(resources_.data(boot_.fontFile))) {
            if (chunk.tag != "COLR") continue;
            In in(chunk.data);
            const uint32_t number = in.u32();
            std::array<uint32_t, 4>& colors = panelColors_[number];
            for (uint32_t& c : colors) {
                c = 0;
                for (int i = 0; i < 4; ++i) c = (c << 8) | in.u8();
            }
        }
    }
    if (!itemPointerPicture_ && resources_.has("UI_InvCursors")) itemPointerPicture_ = resources_.image("UI_InvCursors");
    // (The panels' files and pictures are the look's own archive's, named as the character's default look: the main
    // archive has entries of the same names, the conversations' texts among them. A standalone file still wins.)
    panelArchive_ = boot_.players.empty() ? std::string() : boot_.players[0].defaultLook;
    const PanelLibrary library = form<PanelLibrary>(Layout::panelLibrary);
    panels_.setByteAfterFlag(!isAnyOf(library, {PanelLibrary::none, PanelLibrary::stopsClicks}));
    // (Game 17's library finds a panel's control as game 16's does (its panels then pass a click down: see
    // setPassDown below); it first carries the point through the interface's transform, which game 17 sets to the
    // interface's 800 by 600 laid on its drawing area of the screen: the panels here are drawn and given the point in
    // the interface's own 800 by 600, so there is nothing more to carry.)
    panels_.setTopPanelTakesClick(library == PanelLibrary::stopsClicks || library == PanelLibrary::passesClicks);
    panels_.setButtonBlend(library != PanelLibrary::none);
    // (The libraries' text shadows: game 16's by the kind of control, games 17's and 18's by each control's
    // own byte.)
    panels_.setTextShadow(library == PanelLibrary::passesClicksScaledFonts ? PanelLibrary::passesClicks : library);
    // (Check boxes send 3 in games 16 to 18; a slider's drag ends with 1 in game 16, 7 in 17 and 18, in their
    // libraries.)
    panels_.setClickSendsControlEvent(library != PanelLibrary::none, library == PanelLibrary::stopsClicks ? ndui::kOnClick : ndui::kOnSlid);
    panels_.setButtonClickEvent(library != PanelLibrary::none);
    panels_.setPanelClickEvent(library != PanelLibrary::none);
    // (Games 17's and 18's libraries: no panel stops a click by its picture or rectangle; see setPassDown.)
    panels_.setPassDown(library == PanelLibrary::passesClicks || library == PanelLibrary::passesClicksScaledFonts);
    // (Game 16's library sets the engine's pointer over its panels itself; 17's and 18's leave it to the scripts.)
    panels_.setCursorOverPanels(library == PanelLibrary::stopsClicks);
    // (Games 16's to 18's libraries: a slider is live while held; each game's press its own.)
    panels_.setLiveSlider(library);
    panels_.setSenderValues(library == PanelLibrary::passesClicksScaledFonts ? PanelLibrary::passesClicks : library);
    // (LF never breaks a line in a font written with no wrapping: games 16, 17 and 18, in their libraries.)
    panels_.setLfOnLine(library != PanelLibrary::none);
    // (Game 16's library counts a panel's showings; 17's and 18's set it shown or hidden: see setShowCounted.)
    panels_.setShowCounted(library != PanelLibrary::passesClicks && library != PanelLibrary::passesClicksScaledFonts);
    // (A list's actions as each game's library (16, 17 and 18) takes them: see setListActions.)
    panels_.setListActions(library == PanelLibrary::passesClicksScaledFonts ? PanelLibrary::passesClicks : library);
    // (A control's own actions as each game's library (16, 17 and 18) takes them: see
    // setControlActions.)
    panels_.setControlActions(library == PanelLibrary::passesClicks ? PanelLibrary::stopsClicks : library);
    // (Scroll bars and scrolling panels as each game's library (16, 17 and 18) takes them: see
    // setScrollBars.)
    panels_.setScrollBars(library);
    // (Marked text set as each game's library sets it: game 17's library sets it as game 16's does.)
    panels_.setMarkup(library == PanelLibrary::passesClicks ? PanelLibrary::stopsClicks : library);
    panels_.load(
        [this](const std::string& name) {
            if (!resources_.standalone(name)) {
                Bytes own = resources_.dataFrom(panelArchive_, name);
                if (!own.empty()) return own;
            }
            return resources_.has(name) ? resources_.data(name) : Bytes();
        },
        boot_.panelMain.empty() ? std::string("UI_Main") : boot_.panelMain, *panelHost_);
    // The items: each inventory button names its item's number, what becomes of it when used, its close-up scene and
    // its picture (read in the panels; the item list of the earlier games' boot data is no longer there).
    for (ndui::Panel& p : panels_.all()) {
        for (const ndui::Control& c : p.children) {
            if (c.kind != ndui::Kind::InvButton || c.invItem < 0) continue;
            if (boot_.items.size() <= size_t(c.invItem)) boot_.items.resize(size_t(c.invItem) + 1);
            ItemInfo& item = boot_.items[size_t(c.invItem)];
            item.name = c.name;
            item.keep = uint16_t(c.invKind);
            // (A scene for an item looked at (3) and for one used from the inventory (4 and 6), as in the original.)
            item.scene = c.invKind == 3 || c.invKind == 4 || c.invKind == 6 ? uint16_t(c.invScene) : kNoScene;
            item.icon = c.source2;
            if (!itemIcons_ && resources_.has(c.texture2)) itemIcons_ = resources_.image(c.texture2);
        }
    }
    // (Game 17: the items are the inventory file's, which the boot summary names, as game 17 reads them: a count,
    // then each item's number, name, what it does when clicked (1 kept in hand, 3 looked at, 4 and 6 used from the
    // inventory), the scene it opens (by name), a number for kind 4, and its picture's place.)
    if (has(Feature::inventoryFile) && !boot_.inventoryFile.empty() && resources_.has(boot_.inventoryFile)) {
        for (const Chunk& chunk : parseChunks(resources_.data(boot_.inventoryFile))) {
            if (chunk.tag != "INVD") continue;
            In in(chunk.data);
            const uint16_t count = in.u16();
            for (uint16_t i = 0; i < count && in.remaining() >= 90; ++i) {
                const uint16_t id = in.u16();
                const std::string name = in.name();
                const uint32_t behavior = in.u32();
                const std::string scene = in.name();
                const int16_t number = in.s16();
                Rect written;
                written.left = in.s32();
                written.top = in.s32();
                written.right = in.s32();
                written.bottom = in.s32();
                Rect icon = written;  // (taken as a record's rectangle is: see In::rect)
                if (icon.right > icon.left && icon.bottom > icon.top) {
                    ++icon.right;
                    ++icon.bottom;
                }
                if (boot_.items.size() <= id) boot_.items.resize(size_t(id) + 1);
                ItemInfo& item = boot_.items[id];
                item.name = name;
                item.keep = uint16_t(behavior);
                item.scene = (behavior == 3 || behavior == 4 || behavior == 6) && !scene.empty() ? sceneNumberFor(scene) : kNoScene;
                item.icon = icon;
                item.iconAsWritten = written;
                if (has(Feature::inventoryIndexSync)) item.index = number;  // (games 17 and 18: see syncInventoryButtons)
            }
        }
    }
    // (The pointer list ends with a pair for each item: with the items now known, what comes before is the game's own.)
    const size_t shapes = boot_.pointerShapes.size(), itemPairs = boot_.items.size() * 2;
    if (shapes > itemPairs) boot_.pointerKinds = (shapes - itemPairs) / 2;
    log("interface: " + std::to_string(panels_.all().size()) + " panels");
    invButtons_.clear();  // (games 17 and 18: the panels read afresh hold no item buttons; see syncInventoryButtons)
    invRebuild_ = true;
}

void Engine::composePanels() {
    // The game's picture stretched to the panels' size, each point mixed from the four nearest of the smaller picture
    // (as game 16 does: it draws its game into a picture that a sprite of the D3DX library lays stretched
    // on the screen, and that sprite's begin sets the linear filter, which mixes the four nearest), then the panels
    // over it.
    if (panelScreen_.width != kPanelWidth || panelScreen_.height != kPanelHeight) panelScreen_.resize(kPanelWidth, kPanelHeight);
    panelScreen_.letters.clear();  // (drawn afresh: see Typefaces::look)
    const int32_t sw = screen_.width, sh = screen_.height;
    for (int32_t y = 0; y < kPanelHeight; ++y) {
        const int64_t fy = std::max<int64_t>(0, (int64_t(y) * 2 + 1) * sh * 128 / kPanelHeight - 128);
        const int32_t y0 = int32_t(std::min<int64_t>(fy >> 8, sh - 1)), y1 = std::min(y0 + 1, sh - 1);
        const uint32_t wy = uint32_t(fy & 0xFF);
        uint32_t* out = &panelScreen_.pixels[size_t(y) * kPanelWidth];
        const uint32_t* r0 = &screen_.pixels[size_t(y0) * sw];
        const uint32_t* r1 = &screen_.pixels[size_t(y1) * sw];
        for (int32_t x = 0; x < kPanelWidth; ++x) {
            const int64_t fx = std::max<int64_t>(0, (int64_t(x) * 2 + 1) * sw * 128 / kPanelWidth - 128);
            const int32_t x0 = int32_t(std::min<int64_t>(fx >> 8, sw - 1)), x1 = std::min(x0 + 1, sw - 1);
            const uint32_t wx = uint32_t(fx & 0xFF);
            uint32_t c = 0xFF000000u;
            for (int shift = 0; shift < 24; shift += 8) {
                const uint32_t a = (r0[x0] >> shift) & 0xFF, b = (r0[x1] >> shift) & 0xFF, d = (r1[x0] >> shift) & 0xFF, e = (r1[x1] >> shift) & 0xFF;
                const uint32_t top = a * (256 - wx) + b * wx, bottom = d * (256 - wx) + e * wx;
                c |= ((top * (256 - wy) + bottom * wy) >> 16) << shift;
            }
            out[x] = c;
        }
    }
    panels_.setClock(totalTimeMs_);
    panels_.draw(panelScreen_);
}

void Engine::takePanelKeys() {
    // The save box's name takes the keys while the box shows: letters, numbers, spaces and marks, backspace, and
    // Enter to save. (Games 16 to 18: each change is told to the box's own actions of any cause, which hand the name to
    // the save box (see PanelHost::saveBox), and Enter to its Enter actions, as the library tells an edit box's.)
    const ndui::Panel* box = panels_.panel("SaveDialog");
    if (!box || !box->visible()) return;
    keyboardRequested_ = true;
    typingRequestedChars_.clear();
    ndui::Control* name = panels_.control("SaveName");
    if (!name) return;
    const auto tell = [this](const std::vector<ndui::Action>& actions, int32_t cause) {
        for (const ndui::Action& a : actions) {
            if (a.cause == cause) panels_.act(a, "SaveName");
        }
    };
    for (int k = takeKey(); k >= 0; k = takeKey()) {
        if (k == 13) {
            if (has(Feature::panelInterface)) tell(std::vector<ndui::Action>(name->actions), ndui::kOnEnter);
            else panels_.act({ndui::kOnEnter, ndui::kCommit, "Engine_Saver", false, 0, ""}, "SaveName");
            return;
        }
        const bool changed = k == 8 ? !name->text.empty() : k >= 32 && k < 127 && name->text.size() < 32;
        if (!changed) continue;
        if (k == 8) name->text.pop_back();
        else name->text += char(k);
        if (has(Feature::panelInterface)) {
            tell(std::vector<ndui::Action>(name->actions), ndui::kOnUse);
            name = panels_.control("SaveName");  // (the actions may have changed the panels)
            if (!name) return;
        }
    }
}

void Engine::disableChoicesBut(int keep) {
    // (As game 17's conversation does: the interface's disable sent to every reply control but the one picked.)
    if (ndui::Control* group = panels_.control("ConvoResponses")) {
        for (size_t i = 0; i < group->parts.size(); ++i) {
            if (int(i) != keep) group->parts[i].enabled = false;
        }
    }
}

void Engine::syncPanels() {
    // The conversation box: up while there are replies to choose from, with what was said and the replies.
    // (Game 17: the box shows as the first conversation opens and goes as the last open one's
    // record goes, at its scene's change, whichever stream they are on; the replies are written into it as offered.
    // Game 18 the same.)
    // (Game 16: the box is given the value 0 and shown as each line starts, and hidden as a
    // started line's record goes, the inventory button ShowInv enabled with it; the replies are written into it as
    // offered.)
    if (has(Feature::convoBoxPerLine)) {
        const std::vector<bool> asks = std::move(*convoBoxAsks_);
        convoBoxAsks_->clear();
        for (const bool show : asks) {
            if (show) {
                panelCommand(ndui::kCommit, "ConvoDialog", "", 0);
                panelCommand(ndui::kShow, "ConvoDialog", "", 0);
            } else {
                panelCommand(ndui::kHide, "ConvoDialog", "", 0);
                panelCommand(ndui::kEnable, "ShowInv", "", 0);
            }
        }
        if (choices_ != panelChoices_) {
            panelChoices_ = choices_;
            if (!choices_.empty()) {
                panels_.setText("ConvoCCText", textKind_ == TextKind::Conversation ? caption_ : std::string());
                panels_.setChoices("ConvoResponses", "ConvoResponse", choices_);
            }
        }
    } else if (has(Feature::convoBoxWhileOpen)) {
        const bool open = *openConversations_ > 0;
        const ndui::Panel* box = panels_.panel("ConvoDialog");
        if (choices_ != panelChoices_) {
            panelChoices_ = choices_;
            if (!choices_.empty()) {
                panels_.setText("ConvoCCText", textKind_ == TextKind::Conversation ? caption_ : std::string());
                panels_.setChoices("ConvoResponses", "ConvoResponse", choices_);
            }
        }
        if (box && open && !box->visible()) panelCommand(ndui::kShow, "ConvoDialog", "", 0);
        else if (box && !open && box->visible()) panelCommand(ndui::kHide, "ConvoDialog", "", 0);
    } else if (choices_ != panelChoices_) {
        panelChoices_ = choices_;
        if (!choices_.empty()) {
            panels_.setText("ConvoCCText", textKind_ == TextKind::Conversation ? caption_ : std::string());
            panels_.setChoices("ConvoResponses", "ConvoResponse", choices_);
            if (const ndui::Panel* p = panels_.panel("ConvoDialog"); p && !p->visible()) panelCommand(ndui::kShow, "ConvoDialog", "", 0);
        } else if (const ndui::Panel* p = panels_.panel("ConvoDialog"); p && p->visible()) {
            panelCommand(ndui::kHide, "ConvoDialog", "", 0);
        }
    }
    // (game 16) The task list is made afresh as it comes up (its panel tells the engine only of its hiding).
    if (const ndui::Panel* p = panels_.panel("TasklistDialog")) {
        if (p->visible() && !listShown_[1]) rebuildList(false);
        listShown_[1] = p->visible();
    }
    if (has(Feature::inventoryIndexSync)) syncInventoryButtons();
    // An inventory button shows while its item is carried and not in hand. (One that names no item is a button of the
    // interface drawn as an inventory button, game 18's ShowPDA and ShowPaperDoll: the game's records
    // show and hide it themselves, as scenes 1 and 6429 do the PDA's, so it is left to them.)
    for (ndui::Panel& p : panels_.all()) {
        bool changed = false;
        for (ndui::Control& c : p.children) {
            if (c.kind != ndui::Kind::InvButton || c.invItem < 0) continue;
            const bool carried = hasItem(c.invItem) && heldItem_ != c.invItem;
            if (c.visible != carried) {
                c.visible = carried;
                changed = true;
            }
        }
        if (changed) panels_.relayout(p);
    }
}

// (Games 17 and 18: the inventory has a button for
// each item it holds that is not in hand, each made as the item comes in (or comes back from the hand) from the
// InvButton template into InvDialog, last among its controls, named as the item, and given the item's icon (the
// rectangle the inventory file writes, as the button's second picture's part); an item taken in hand or taken away has
// its button destroyed. The look's interface load of every player switch (a new game's and a load's too) and the cheat
// menu's going to the scenes typed destroy them all and make them again in the item list's order. With each button
// made, an item whose number in the inventory file is not -4 binds the button, by its name, to the value of that number
// in the value table, which hands the value to it at once and at each change of it; the library's inventory button
// takes a value as its text, cut to a whole number between two spaces.)
void Engine::syncInventoryButtons() {
    if (!panels_.panel("InvDialog")) return;
    const auto wanted = [this](size_t i) { return hasItem(int16_t(i)) && heldItem_ != int16_t(i); };
    const auto make = [this](size_t i) {
        const ItemInfo& item = boot_.items[i];
        if (!panels_.create(item.name, "InvButton", "InvDialog")) {
            log("inventory: no button made for " + item.name);
            return;
        }
        if (ndui::Control* c = panels_.control(item.name)) {
            c->invItem = int16_t(i);
            c->invKind = item.keep;
            c->source2 = item.iconAsWritten;
        }
        invButtons_.push_back(int16_t(i));
    };
    if (invRebuild_) {
        invRebuild_ = false;
        for (const int16_t i : invButtons_) panels_.destroy(boot_.items[size_t(i)].name);
        invButtons_.clear();
        for (size_t i = 0; i < boot_.items.size(); ++i) {
            if (wanted(i)) make(i);
        }
    } else {
        for (auto it = invButtons_.begin(); it != invButtons_.end();) {
            if (wanted(size_t(*it))) {
                ++it;
                continue;
            }
            panels_.destroy(boot_.items[size_t(*it)].name);
            it = invButtons_.erase(it);
        }
        // (Several coming in at one step are made in the order they came.)
        for (const int16_t i : itemOrder_) {
            if (i >= 0 && size_t(i) < boot_.items.size() && wanted(size_t(i)) &&
                std::find(invButtons_.begin(), invButtons_.end(), i) == invButtons_.end()) {
                make(size_t(i));
            }
        }
    }
    for (const int16_t i : invButtons_) {
        const ItemInfo& item = boot_.items[size_t(i)];
        if (item.index == -4 || item.index < 0 || size_t(item.index) >= kValueCount) continue;
        ndui::Control* c = panels_.control(item.name);
        if (!c) continue;
        const std::string text = " " + std::to_string(int64_t(std::trunc(value(size_t(item.index))))) + " ";
        if (c->text != text) c->text = text;
    }
}

// (Games 17 and 18: the inventory's handler. 12, from an item's button: an item in hand goes
// back in, else the button's item, found by the sender's name, is used as a click on it uses it (Engine::takeItemNow);
// 13 (InvDialog's click) puts an item in hand back. Its 1, 2 and 3 (add, take away, either by the value) are sent by
// nothing of game 17's interface or records but the cheat menu's inventory page, which takes them itself. The use
// asks nothing of whether the item is carried: a button of the interface named as an item run on its own stream (4,
// 6), game 18's PDA button, begins that item's stream.)
void Engine::inventoryAction(const ndui::Action& a, const std::string& sender) {
    switch (a.type) {
        case ndui::kSet:
            if (heldItem_ != -1) {
                takeItemNow(-1);
                break;
            }
            for (size_t i = 0; i < boot_.items.size(); ++i) {
                if (boot_.items[i].name == sender) {
                    if (!hasItem(int16_t(i)) && openItemByKeep(int16_t(i))) break;
                    takeItemNow(int16_t(i));
                    break;
                }
            }
            break;
        case ndui::kCommit:
            if (heldItem_ != -1) takeItemNow(-1);
            break;
        default:
            log("inventory: action " + std::to_string(a.type) + " from " + sender + " is not done");
            break;
    }
}

void Engine::panelCommand(uint32_t type, const std::string& victim, const std::string& text, double value) {
    ndui::Action a;
    a.type = type;
    a.victim = victim;
    a.text = text;
    a.value = value;
    panels_.act(a, "");
}

void Engine::panelPointToGame(int32_t& x, int32_t& y) const {
    if (panels_.loaded() && screen_.width > 0 && screen_.height > 0) {
        x = x * screen_.width / kPanelWidth;
        y = y * screen_.height / kPanelHeight;
    }
    x -= boot_.viewport.left;
    y -= boot_.viewport.top - sceneScroll();
}

}  // namespace krol::game
