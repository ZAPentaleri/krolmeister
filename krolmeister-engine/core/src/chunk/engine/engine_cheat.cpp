// Part of the Krolmeister Project (2019-2026).
// The chunk engine's cheat menus, in three parts: game 18's Flags, Variables and Timers sheet (first),
// the cheat key and cheat menu of games 17 and 18, and the makers' cheat sheet of games 1 to 16.
//
// Game 18's Flags, Variables and Timers sheet: the makers' cheat menu's three tabs open a window of the original's
// own there (a Windows property sheet), which cannot be shown as such; Krolmeister draws a sheet of its own
// in its place (DD-040), with the original's wording where it is generic. As the original's,
// it shows every flag (by its name in the game's flag table), every variable and every timer, takes changes, and
// carries them out on Apply or OK; Cancel and Escape drop them.

#include "../engine.h"
#include "engine_internal.h"
#include "dialog_sheet.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace krol::game {

namespace {
constexpr Rect kSheet{120, 60, 680, 540};
constexpr int32_t kRow = 18;
constexpr Rect kList{132, 132, 668, 456};
const char* const kTabs[3] = {"Flags", "Variables", "Timers"};
const char* const kButtons[3] = {"Apply", "OK", "Cancel"};
Rect tabRect(int i) { return Rect{132 + i * 120, 96, 132 + i * 120 + 112, 122}; }
Rect buttonRect(int i) { return Rect{432 + i * 82, 500, 432 + i * 82 + 74, 526}; }
constexpr Rect kValueBox{132, 466, 420, 490};
}  // namespace

// (The game's flag table, as its file names it in the summary: an "EVNT" part of 33-byte names, each followed by the
// flag's number.)
void Engine::readFlagNames() {
    flagNames_.clear();
    if (boot_.flagsFile.empty() || !resources_.has(boot_.flagsFile)) return;
    Bytes data;
    try {
        data = resources_.data(boot_.flagsFile);
    } catch (const Error&) {
        return;
    }
    const char tag[] = "EVNT";
    const auto at = std::search(data.begin(), data.end(), tag, tag + 4);
    if (at == data.end()) return;
    size_t p = size_t(at - data.begin()) + 8;
    while (p + 35 <= data.size()) {
        const char* name = reinterpret_cast<const char*>(&data[p]);
        const size_t length = strnlen(name, 33);
        if (length == 0) break;
        const int16_t label = int16_t(data[p + 33] | (data[p + 34] << 8));
        flagNames_.emplace_back(label, std::string(name, length));
        p += 35;
    }
}

void Engine::openFlagSheet() {
    if (flagNames_.empty()) readFlagNames();
    sheetOpen_ = true;
    mixer_.setPaused(true);  // (still paused, as the cheat menu it comes from)
    sheetTab_ = 0;
    sheetTop_ = 0;
    sheetSelected_ = -1;
    sheetTyped_.clear();
    sheetFlags_.clear();
    sheetValues_.clear();
    sheetTimers_.clear();
    log("cheat sheet: open");
}

int Engine::flagSheetRows() const {
    if (sheetTab_ == 0) return int(flagNames_.size());
    if (sheetTab_ == 1) return int(values_.size());
    return int(timers_.size());
}

std::string Engine::flagSheetLine(int row) const {
    char line[96];
    if (sheetTab_ == 0) {
        const auto& [label, name] = flagNames_[size_t(row)];
        const auto changed = sheetFlags_.find(label);
        const int value = changed != sheetFlags_.end() ? changed->second : (flag(label, 1) ? 1 : 0);
        std::snprintf(line, sizeof line, "%d  %s\t%d%s", int(label), name.c_str(), value, changed != sheetFlags_.end() ? " *" : "");
    } else if (sheetTab_ == 1) {
        const auto changed = sheetValues_.find(row);
        const double value = changed != sheetValues_.end() ? changed->second : values_[size_t(row)];
        std::snprintf(line, sizeof line, "%d\t%g%s", row, value, changed != sheetValues_.end() ? " *" : "");
    } else {
        const Timer& t = timers_[size_t(row)];
        const auto changed = sheetTimers_.find(row);
        const uint32_t ms = changed != sheetTimers_.end() ? changed->second : t.elapsedMs;
        std::snprintf(line, sizeof line, "%d  %s\t%u.%03u%s", row, t.state == Timer::kOff ? "off" : "on", ms / 1000, ms % 1000,
                      changed != sheetTimers_.end() ? " *" : "");
    }
    return line;
}

void Engine::applyFlagSheet() {
    for (const auto& [label, value] : sheetFlags_) setFlag(label, uint8_t(value));
    for (const auto& [index, value] : sheetValues_) setValue(size_t(index), value);
    for (const auto& [index, ms] : sheetTimers_) timer(size_t(index)).elapsedMs = ms;
    log("cheat sheet: " + std::to_string(sheetFlags_.size() + sheetValues_.size() + sheetTimers_.size()) + " changes carried out");
    sheetFlags_.clear();
    sheetValues_.clear();
    sheetTimers_.clear();
}

void Engine::closeFlagSheet() {
    sheetOpen_ = false;
    mixer_.setPaused(false);
    log("cheat sheet: shut");
}

// (While the sheet is up the game waits, as under the cheat menu. A click on a tab shows its page; on a flag's line it
// turns the flag; on another line it chooses it, and figures typed then (Enter) give its new value; the strip at the
// list's right turns a page up or down; Apply carries the changes out, OK too and shuts the sheet, Cancel or Escape
// shut it and drop them.)
void Engine::tickFlagSheet() {
    const bool released = pointerWasDown_ && !pointerDown_;
    pointerWasDown_ = pointerDown_;
    rightWasDown_ = rightDown_;
    const int32_t x = panelX_, y = panelY_;
    const int rows = flagSheetRows();
    const int showing = kList.height() / kRow;
    if (released) {
        for (int i = 0; i < 3; ++i) {
            if (tabRect(i).contains(x, y) && sheetTab_ != i) {
                sheetTab_ = i;
                sheetTop_ = 0;
                sheetSelected_ = -1;
                sheetTyped_.clear();
            }
        }
        if (buttonRect(0).contains(x, y)) applyFlagSheet();
        if (buttonRect(1).contains(x, y)) {
            applyFlagSheet();
            closeFlagSheet();
        }
        if (buttonRect(2).contains(x, y)) closeFlagSheet();
        if (kList.contains(x, y)) {
            if (x >= kList.right - 16 && rows > showing) {
                const bool up = y < (kList.top + kList.bottom) / 2;
                sheetTop_ = std::clamp(sheetTop_ + (up ? -(showing - 1) : showing - 1), 0, rows - showing);
            } else {
                const int row = sheetTop_ + (y - kList.top) / kRow;
                if (row < rows) {
                    sheetSelected_ = row;
                    sheetTyped_.clear();
                    if (sheetTab_ == 0) {
                        const int16_t label = flagNames_[size_t(row)].first;
                        const auto changed = sheetFlags_.find(label);
                        const int now = changed != sheetFlags_.end() ? changed->second : (flag(label, 1) ? 1 : 0);
                        sheetFlags_[label] = 1 - now;
                    }
                }
            }
        }
    }
    for (int k = takeKey(); k >= 0 && sheetOpen_; k = takeKey()) {
        if (k == 27) {
            closeFlagSheet();
        } else if (k == 13) {
            if (sheetSelected_ >= 0 && !sheetTyped_.empty()) {
                const double v = std::atof(sheetTyped_.c_str());
                if (sheetTab_ == 1) sheetValues_[sheetSelected_] = v;
                if (sheetTab_ == 2) sheetTimers_[sheetSelected_] = uint32_t(std::max(0.0, v) * 1000);
            }
            sheetTyped_.clear();
        } else if (k == 8) {
            if (!sheetTyped_.empty()) sheetTyped_.pop_back();
        } else if (sheetTab_ != 0 && sheetSelected_ >= 0 && ((k >= '0' && k <= '9') || k == '.' || k == '-') && sheetTyped_.size() < 16) {
            sheetTyped_ += char(k);
        }
    }
    keyboardWanted_ = sheetOpen_;
    typingChars_.clear();
    plainKeysWanted_ = arrowsWanted_ = spaceWanted_ = false;
    keyCodesWanted_.reset();
    arrows_.clear();
    render();
}

void Engine::renderFlagSheet() {
    if (!sheetOpen_) return;
    Surface& out = panels_.loaded() ? panelScreen_ : screen_;
    const auto write = [&](const std::string& text, int32_t left, int32_t top, int32_t width) {
        const Surface s = typesetText(text, uint32_t(std::max<int16_t>(boot_.figuresFont, 0)), width, -1, false, 3);
        blit(out, left, top, s, s.bounds(), out.bounds());
    };
    fill(out, kSheet, rgb(24, 40, 44));
    fill(out, Rect{kSheet.left, kSheet.top, kSheet.right, kSheet.top + 28}, rgb(36, 66, 72));
    write("Cheat Sheet", kSheet.left + 10, kSheet.top + 6, 400);
    for (int i = 0; i < 3; ++i) {
        fill(out, tabRect(i), i == sheetTab_ ? rgb(70, 110, 118) : rgb(44, 70, 76));
        write(kTabs[i], tabRect(i).left + 10, tabRect(i).top + 5, 100);
    }
    fill(out, kList, rgb(60, 70, 72));
    const int rows = flagSheetRows();
    const int showing = kList.height() / kRow;
    for (int n = 0; n < showing && sheetTop_ + n < rows; ++n) {
        const int row = sheetTop_ + n;
        const Rect line{kList.left, kList.top + n * kRow, kList.right - 16, kList.top + (n + 1) * kRow};
        if (row == sheetSelected_) fill(out, line, rgb(90, 120, 126));
        const std::string text = flagSheetLine(row);
        const size_t tab = text.find('\t');
        write(text.substr(0, tab), line.left + 4, line.top + 1, line.width() - 160);
        if (tab != std::string::npos) write(text.substr(tab + 1), line.right - 150, line.top + 1, 150);
    }
    if (rows > showing) {
        const int32_t top = kList.top + int32_t(int64_t(kList.height()) * sheetTop_ / rows);
        const int32_t bottom = kList.top + int32_t(int64_t(kList.height()) * std::min(rows, sheetTop_ + showing) / rows);
        fill(out, Rect{kList.right - 6, top, kList.right - 2, std::max(bottom, top + 2)}, rgb(200, 210, 210));
    }
    fill(out, kValueBox, rgb(60, 70, 72));
    if (sheetTab_ != 0 && sheetSelected_ >= 0) write("Value: " + sheetTyped_ + "_", kValueBox.left + 6, kValueBox.top + 4, kValueBox.width() - 8);
    for (int i = 0; i < 3; ++i) {
        fill(out, buttonRect(i), rgb(44, 70, 76));
        write(kButtons[i], buttonRect(i).left + 12, buttonRect(i).top + 5, 60);
    }
}

// ── the cheat key and the cheat menu (games 17 and 18) ─────────────────

// (Game 18's cheat-mode keys besides C, either case: with a scene being played, D shows
// or hides the makers' figures, F turns a mark of its own on or off (turning it on shows the figures too) and V
// turns a setting nothing reads; with the figures showing, M and S add the films and the sounds playing, and T
// steps which timer's figure shows (0 to 19, back with Shift); P, in cheat mode at all, takes a picture of the
// screen. Game 17: the same keys but S, which it does not have, so its figures never list
// the sounds.)
bool Engine::cheatModeKey(uint8_t character) {
    if (!hasCheatMenu() || !cheatMode_ || keyboardWanted_ || plainKeysWanted_) return false;
    const char c = char(std::toupper(character));
    const bool playing = screen_now_ == Screen::Game && panels_.loaded() && !cheatOpen_;
    switch (c) {
        case 'D':
            if (!playing) return false;
            cheatFigures_ = !cheatFigures_;
            return true;
        case 'F':
            if (!playing) return false;
            cheatFast_ = !cheatFast_;
            if (cheatFast_) cheatFigures_ = true;
            return true;
        case 'V':
            return playing;
        case 'M':
            if (!cheatFigures_) return false;
            cheatFilms_ = !cheatFilms_;
            return true;
        case 'S':
            if (!has(Feature::figuresKeyS) || !cheatFigures_) return false;
            cheatSounds_ = !cheatSounds_;
            return true;
        case 'T':
            if (!cheatFigures_) return false;
            cheatTimer_ = (cheatTimer_ + (shiftHeld_ ? 19 : 1)) % 20;
            return true;
        case 'P':
            takeScreenPicture();
            return true;
        default:
            return false;
    }
}

// The makers' cheat menu of games 17 and 18: a panel of the interface's own, shown over
// the scene, which waits; its Scenes page lists the streams running and takes a scene typed for the one chosen (a
// number alone named as "s" and the number), each gone to on that stream when the menu's OK is pressed or Enter is
// typed. Its Load and Save keep a game of the menu's own, and a stream can be begun from it. Its Flags, Variables and
// Timers pages are a window of the original's own: here a panel of this engine's own (engine_cheat.cpp).
// Game 17's menu is game 18's, page for page.
void Engine::openCheat() {
    if (!panels_.panel("CheatDialog")) return;
    cheatOpen_ = true;
    // (Games 17 and 18, in their main loops: C pauses every stream and every sound channel, unless
    // they are paused already, before the menu opens.)
    mixer_.setPaused(true);
    cheatScenes_.clear();
    cheatNewStream_.clear();
    cheatSceneText_.clear();
    std::vector<std::string> names{"MainStream"};
    for (const SideStream& s : streams_) names.push_back(s.name);
    for (const auto& s : parallelStreams_) {
        if (!s->main && !s->ended) names.push_back(s->name);
    }
    cheatStream_ = names.front();
    if (ndui::Control* list = panels_.control("StreamList")) {
        list->items = names;
        list->selected = cheatStream_;
    }
    if (ndui::Control* box = panels_.control("SceneName")) box->text.clear();
    fillCheatInventory();
    showCheatStream(cheatStream_);
    panelCommand(ndui::kShow, "CheatDialog", "", 0);
    log("cheat menu: open");
}

// (Game 18, as it fills the cheat menu's inventory page: every item of the game by name, held ones
// marked "X " and the others led by three spaces, the marks as the page keeps them while it is up.)
std::string Engine::cheatInvLine(size_t item) const {
    return (item < cheatInvHas_.size() && cheatInvHas_[item] ? "X " : "   ") + boot_.items[item].name;
}

void Engine::fillCheatInventory() {
    cheatInvHas_.assign(boot_.items.size(), false);
    cheatInvItem_ = -1;
    std::vector<std::string> lines;
    for (size_t i = 0; i < boot_.items.size(); ++i) {
        cheatInvHas_[i] = hasItem(int16_t(i)) || heldItem() == int16_t(i);
        lines.push_back(cheatInvLine(i));
    }
    if (ndui::Control* list = panels_.control("CheatInvList")) {
        list->items = lines;
        list->selected.clear();
        list->firstLine = 0;
    }
    for (const char* name : {"CheatInvDetailHeaders", "CheatInvDetails"}) {
        if (ndui::Control* c = panels_.control(name)) c->text.clear();
    }
}

// (Game 18, as it shows a stream chosen in the cheat menu: its scene's frame, picture, time (minutes and
// seconds) and the stream that began it.)
void Engine::showCheatStream(const std::string& name) {
    const bool main = name == "MainStream";
    const ParallelStream* s = main ? mainStreamEntry() : parallelStream(name);
    if (!s) return;
    // (The menu is up between frames: the main stream's state is the engine's, a side stream's its own.)
    const uint32_t frame = main ? current_.frame : s->current.frame;
    const std::string& art = main ? sceneArt_ : s->artName;
    const uint32_t seconds = (main ? sceneTimeMs_ : s->sceneTimeMs) / 1000;
    char time[24];
    std::snprintf(time, sizeof time, "%u:%02u", seconds / 60, seconds % 60);
    if (ndui::Control* c = panels_.control("StreamDetailHeaders")) c->text = "Frame:<n>Bg:<n>Time:<n>Creator:";
    if (ndui::Control* c = panels_.control("StreamDetails")) {
        c->text = std::to_string(frame) + "<n>" + art + "<n>" + time + "<n>" + (main ? std::string() : s->parent);
    }
}

void Engine::closeCheat() {
    if (!cheatOpen_) return;
    cheatOpen_ = false;
    mixer_.setPaused(false);
    cheatScenes_.clear();
    panelCommand(ndui::kHide, "CheatDialog", "", 0);
    log("cheat menu: shut");
}

void Engine::commitCheat() {
    const std::map<std::string, std::string> typed = std::move(cheatScenes_);
    cheatScenes_.clear();
    for (const auto& [stream, name] : typed) {
        if (name.empty()) continue;
        if (!resources_.has(name)) {
            log("cheat menu: there is no scene " + name);
            continue;
        }
        SceneChange to;
        to.scene = sceneNumberFor(name);
        log("cheat menu: " + stream + " to " + name);
        changeSceneOn(stream, to);
    }
    // (Game 17: after the scenes typed, the inventory's item buttons are made anew; see
    // syncInventoryButtons.)
    if (has(Feature::inventoryIndexSync)) invRebuild_ = true;
}

void Engine::cheatAction(const ndui::Action& a, const std::string& sender) {
    if (a.victim == "Engine_Cheat") {
        // (As in the originals: 1 opens the menu, 2 shuts it, 13 goes to the scenes typed. Games 17 and 18:
        // 5 shuts the menu and loads the game the menu last kept, 6 goes to the scenes typed and
        // then keeps the game, the menu staying up; 30, the Flags, Variables and Timers tabs, shuts the menu and opens
        // the sheet.)
        if (a.type == ndui::kShow) {
            openCheat();
        } else if (a.type == ndui::kHide) {
            closeCheat();
        } else if (a.type == ndui::kCommit) {
            commitCheat();
        } else if (a.type == 5) {
            closeCheat();
            loadNamed(kCheatSave);
        } else if (a.type == 30) {
            // (The Flags, Variables and Timers tabs: the menu shuts and the sheet opens, a sheet of Krolmeister's own
            // in place of the original's window.)
            closeCheat();
            openFlagSheet();
        } else if (a.type == 6) {
            commitCheat();
            saveNamed(kCheatSave);
        } else {
            log("cheat menu: action " + std::to_string(a.type) + " from " + sender + " is not built");
        }
        return;
    }
    if (a.victim == "Engine_Inv") {
        // (Games 17 and 18, as they run the cheat menu's inventory page: an item chosen in the list (12) shows its
        // kind and what it names, and the box whether it is held; each of the box's messages (1, 2, 3) turns the
        // entry, giving or taking the item at once and marking its line so.)
        if (a.type == ndui::kSet && sender == "CheatInvList") {
            const ndui::Control* list = panels_.control(sender);
            const std::string line = list ? list->selected : std::string();
            cheatInvItem_ = -1;
            for (size_t i = 0; i < boot_.items.size(); ++i) {
                if (line.size() > 2 && line.substr(line[0] == 'X' ? 2 : 3) == boot_.items[i].name) cheatInvItem_ = int(i);
            }
            if (cheatInvItem_ < 0) return;
            const ItemInfo& item = boot_.items[size_t(cheatInvItem_)];
            const std::string scene = item.scene == kNoScene ? std::string() : "s" + std::to_string(item.scene);
            std::string headers = "Type:", details;
            switch (item.keep) {
                case 1: details = "KeepInHand"; break;
                case 3: headers += "<n>Scene:"; details = "Viewable<n>" + scene; break;
                case 4: headers += "<n>Index:"; details = "Index<n>TABLE_INDEX" + std::to_string(item.index); break;
                case 6: headers += "<n>Scene:"; details = "RunScene<n>" + scene; break;
                default: break;
            }
            if (ndui::Control* c = panels_.control("CheatInvDetailHeaders")) c->text = headers;
            if (ndui::Control* c = panels_.control("CheatInvDetails")) c->text = details;
            if (ndui::Control* c = panels_.control("CheatInvCheckbox")) c->checked = cheatInvHas_[size_t(cheatInvItem_)];
            return;
        }
        if ((a.type == 1 || a.type == 2 || a.type == 3) && cheatInvItem_ >= 0) {
            const size_t i = size_t(cheatInvItem_);
            const bool want = !cheatInvHas_[i];  // (each of the three turns it, as the original does)
            cheatInvHas_[i] = want;
            if (want) addItem(int16_t(i));
            else removeItem(int16_t(i));
            if (ndui::Control* c = panels_.control("CheatInvCheckbox")) c->checked = want;
            if (ndui::Control* list = panels_.control("CheatInvList")) {
                if (i < list->items.size()) list->items[i] = cheatInvLine(i);
                list->selected = cheatInvLine(i);
            }
            log("cheat menu: item " + boot_.items[i].name + (want ? " given" : " taken"));
        }
        return;
    }
    if (a.victim == "Engine_Stream") {
        // (Games 17 and 18: the new stream's name box gives its text (11); the begin button (1)
        // begins a stream of that name with the scene shown in the scene box, the stream chosen as its caller and the
        // begin's usual settings; the name box is then emptied.)
        if (a.type == ndui::kScroll) {
            const ndui::Control* box = panels_.control(sender);
            cheatNewStream_ = box ? box->text : std::string();
            return;
        }
        if (a.type == ndui::kShow) {
            const std::string name = std::move(cheatNewStream_);
            cheatNewStream_.clear();
            if (name.empty() || cheatSceneText_.empty() || !resources_.has(cheatSceneText_)) {
                log("cheat menu: no stream begun (name '" + name + "', scene '" + cheatSceneText_ + "')");
                return;
            }
            ParallelStream* was = streamIn_;
            streamIn_ = cheatStream_ == "MainStream" ? mainStreamEntry() : parallelStream(cheatStream_);
            beginStream(name, cheatSceneText_, 0, false);
            streamIn_ = was;
            return;
        }
    }
    if (a.type != ndui::kSet) return;
    if (a.victim == "Engine_Scene") {
        const ndui::Control* box = panels_.control(sender);
        std::string name = box ? box->text : std::string();
        if (!name.empty() && name[0] >= '0' && name[0] <= '9') name = "s" + name;
        cheatScenes_[cheatStream_] = name;
        cheatSceneText_ = name;
    } else if (a.victim == "Engine_Stream") {
        const ndui::Control* list = panels_.control(sender);
        if (list && !list->selected.empty()) cheatStream_ = list->selected;
        // (Games 17 and 18: the scene box shows the chosen stream's scene.)
        const ParallelStream* chosen = cheatStream_ == "MainStream" ? mainStreamEntry() : parallelStream(cheatStream_);
        if (!chosen) return;
        const SceneChange& at = chosen->main ? current_ : chosen->current;
        const auto named = namedScenes_.find(at.scene);
        cheatSceneText_ = named != namedScenes_.end() ? named->second : "s" + std::to_string(at.scene);
        if (ndui::Control* box = panels_.control("SceneName")) box->text = cheatSceneText_;
        showCheatStream(cheatStream_);
    }
}

void Engine::tickCheat() {
    // (While the menu is up the game's state is the menu's own: the scene, its records and its clocks wait, and the
    // picture stays as it was under the menu. Only the panels take the pointer and the keys.)
    const bool released = pointerWasDown_ && !pointerDown_;
    const bool pressedNow = pointerDown_ && !pointerWasDown_;
    pointerWasDown_ = pointerDown_;
    rightWasDown_ = rightDown_;
    panels_.pointer(panelX_, panelY_, pressedNow, released);
    for (int k = takeKey(); k >= 0 && (cheatOpen_ || windowDisabled_); k = takeKey()) panels_.typeKey(uint8_t(k));
    keyboardWanted_ = (cheatOpen_ || windowDisabled_) && !panels_.focus().empty();
    typingChars_.clear();
    plainKeysWanted_ = arrowsWanted_ = spaceWanted_ = false;
    keyCodesWanted_.reset();
    if (!keyboardWanted_) keys_.clear();
    arrows_.clear();
    render();
}

// ── the makers' cheat sheet of games 1 to 16 ────────────────────────────
//
// A modal property sheet whose
// pages are the original's dialog resources, every control writing into one cheat buffer (a copy of the game's state),
// never into the game; the buffer reaches the game only by the apply. By form:
//  - liveEditsTitledBySet, games 1 to 3: several sheets (game 1: C General {136, 135, 138, 152}, X Events {137, 139
//    to 142, 149, 150}; games 2 and 3: C General, 1, 2 (and 3) Events sheets), opening on a reset buffer, not the
//    game's state; their General page and each Events sheet's first page hold Load Game Settings (the game into the
//    buffer), Load Cheat File, Save Cheat Settings and Apply Cheat Settings (the buffer into the game at once); OK
//    and Cancel apply nothing.
//  - liveEdits, games 4 and 5: one sheet {136, 135, 160, 138, 152}, as form liveEditsTitledBySet.
//  - appliedOnOk, games 6 to 10: {136, 135, 160, 152} (and 187 in 8 to 10), opening on the game's state (the General
//    page's set-up reloads it); Reload Current Settings, Load Cheat File and Save Cheat Settings; OK applies, Cancel
//    nothing.
//  - oneTargetPerTimer, game 11: form appliedOnOk with the General page's ten software timers (a spin shared with the
//    T key).
//  - timerAlarms, games 12 to 14: {136, 135, 188, 152, 187}: timers and their twenty triggers; the Events page a list
//    of the game's flags by name with a search. Game 15: the same. Game 16: {136, 135, 188, 187}; its Load reads the
//    cheat game and applies it at once; the apply first checks that the scene typed exists, else nothing is applied and
//    the sheet stays.
//  - Game V01 (its C): form liveEditsTitledBySet in one sheet of eight pages {136, 135, 137, 139, 140, 141, 142,
//    138}, the General page with the palette index the scene is entered with (1009) and no difficulty or hints, the
//    Events pages without the four buttons; Load Game Settings marks the item in hand held, as game 1's; the apply
//    empties the hand, takes the movement setting off while flag 101 is set (2), and with Restart enters the scene
//    with the buffer's palette index. The cheat file is the boot's LOAD chunk's name for it.
// Here the sheet is drawn by Krolmeister, over the scene, the pages as tabs, each
// control where its dialog puts it (its units taken as Windows' for its 8-point font), its words the dialog's own
// (from the package). The buffer is Krolmeister's own state, and the cheat file is kept in
// Krolmeister's own form under the package's name for it.
namespace {

// The page lists of the sheets (the layout sheetPages), by what they hold. The pages: 136 General, 135 the items, 137,
// 139 to 142, 149, 150 and 153 to 159 events, 138 the logic, 152 the slider puzzle, 160 the flag groups, 187 the
// values, 188 the timers.
enum class SheetPages {
    allInOneSheet = 1,           // one sheet: General, the items, events and the logic
    eventSheets = 2,             // General and three events sheets, the second of six pages
    eventSheetsShortSecond = 3,  // the same, the second events sheet of three pages
    groupsLogicSlider = 4,       // General, the items, the flag groups, the logic and the slider puzzle
    groupsSlider = 5,            // the same without the logic
    groupsSliderValues = 6,      // the same with the values
    timersSliderValues = 7,      // General, the items, the timers, the slider puzzle and the values
    timersValues = 8             // the same without the slider puzzle
};

// The pages of a sheet asked by a game's key (0 its C; 1, 2, 3 its other sheets, where the game has events sheets).
std::vector<uint16_t> sheetPages(SheetPages form, int set) {
    using SP = SheetPages;
    if (form == SP::allInOneSheet) return {136, 135, 137, 139, 140, 141, 142, 138};
    if (form == SP::eventSheets || form == SP::eventSheetsShortSecond) {
        if (set == 0) return {136, 135, 138, 152};
        if (set == 1) return {137, 139, 140, 141, 142, 149, 150};
        if (set == 2) return form == SP::eventSheetsShortSecond ? std::vector<uint16_t>{153, 154, 155} : std::vector<uint16_t>{153, 154, 155, 156, 157, 158};
        return {159};
    }
    if (form == SP::groupsLogicSlider) return {136, 135, 160, 138, 152};
    if (form == SP::groupsSlider) return {136, 135, 160, 152};
    if (form == SP::groupsSliderValues) return {136, 135, 160, 152, 187};
    if (form == SP::timersSliderValues) return {136, 135, 188, 152, 187};
    return {136, 135, 188, 187};  // (game 16: built 135, 136, 188, 187 but added in this order)
}

// (Games 12 to 16's Values page: its 14 word boxes, its 10 float
// boxes and its 5 double boxes, each in the order its window's index counts them.)
constexpr uint16_t kValueWordBoxes[14] = {1384, 1383, 1008, 1007, 1009, 1011, 1013, 1012, 1014, 1023, 1024, 1037, 1039, 1038};
constexpr uint16_t kValueFloatBoxes[10] = {1386, 1385, 1010, 1015, 1016, 1017, 1018, 1019, 1020, 1025};
constexpr uint16_t kValueDoubleBoxes[5] = {1026, 1040, 1041, 1042, 1043};
template <size_t N>
int boxIndex(const uint16_t (&ids)[N], uint16_t id) {
    for (size_t k = 0; k < N; ++k) {
        if (ids[k] == id) return int(k);
    }
    return -1;
}

bool eventsPage(uint16_t resource) { return resource == 137 || (resource >= 139 && resource <= 142) || resource == 149 || resource == 150 || (resource >= 153 && resource <= 159); }

}  // namespace

CheatSheetForm Engine::cheatForm() const {
    const CheatSheetForm form = this->form<CheatSheetForm>(Layout::cheatForm);
    return form == CheatSheetForm::none ? CheatSheetForm::liveEditsTitledBySet : form;
}

// ── the cheat buffer ──

// (The reset at the sheet's opening, games 1 and 2 with 1 for a flag or an item not set or held and 2 for a
// logic condition (its time 0), the others with 0; Restart on; the scene, frame, background top, the timers and the
// player's time 0; the counts of visits cleared. Game 2's values as game 1's.)
void Engine::resetCheatBuffer() {
    CheatBuffer b;
    b.flags.assign(flags_.size(), has(Feature::twoValuedFlags) ? 1 : 0);
    b.items.assign(items_.size(), false);
    b.logic.fill(has(Feature::twoValuedFlags) ? 2 : 0);
    b.values.assign(values_.size(), has(Feature::valuesReadZero) ? 0.0 : kNoValue);
    cheatBuffer_ = b;
}

// The game's state into the buffer (Reload Current Settings; games 1 to 5's Load Game Settings). (Game 1:
// the item in hand is then marked held in the buffer.)
void Engine::reloadCheatBuffer() {
    CheatBuffer& b = cheatBuffer_;
    b.scene = current_.scene;
    b.frame = current_.frame;
    b.top = current_.verticalOffset;
    b.minutes = playerMinutes_;
    b.difficulty = difficulty_;
    b.character = player_;
    b.flags = flags_;
    b.items = items_;
    b.hand = heldItem_;
    b.paletteIndex = uint16_t(paletteIndex_);
    if (has(Feature::cheatHandAsItem) && heldItem_ >= 0 && size_t(heldItem_) < b.items.size()) b.items[size_t(heldItem_)] = true;
    b.timers = timers_;
    b.hints.fill(0);
    std::istringstream hints(keptTextOf("hints left"));
    for (int32_t& h : b.hints) hints >> h;
    b.slider = keptTextOf("slider board");
    b.values = values_;
    b.sceneCounts = sceneCounts_;
    b.resources = resourceValues_;
    // (Game 16: the other characters' amounts, those Krolmeister keeps for a character played before.)
    b.otherResources.clear();
    for (size_t c = 0; has(Feature::cheatSheetPerCharacter) && c < characters_.size(); ++c) {
        if (c != player_ && characters_[c].kept && !characters_[c].resources.empty()) b.otherResources[uint8_t(c)] = characters_[c].resources;
    }
    // (Games 1 to 10: the logic conditions are the reply marks.)
    if (has(Feature::cheatLogicMarks)) {
        b.logic = replyMarks_;
        b.logicMs = replyMarkMs_;
    }
}

// The buffer into the game (OK in games 6 to 16, Apply Cheat Settings in 1 to 5): its blocks copied back, the
// inventory made again from the items marked held (count 0, then each added; game 1 also empties the hand), and with
// Restart the buffer's scene, frame and background top asked for. Game 16 first looks for the scene typed: none, and
// nothing is applied. The logic conditions (games 1 to 10) become the reply marks, so a mark set while a conversation
// waits for its reply picks that reply. (Game 16's scene change takes no background top: its
// own scene change has the scene, the frame and an action to run after it, none here.)
bool Engine::applyCheatBuffer() {
    const CheatBuffer& b = cheatBuffer_;
    // (Game 16: the scene is looked for always, Restart or not; none, and the original beeps and
    // applies nothing. Krolmeister has no beep: the sheet stays as it is.)
    if (has(Feature::cheatSheetPerCharacter) && !resources_.has("S" + std::to_string(b.scene))) {
        log("cheat sheet: there is no scene " + std::to_string(b.scene) + "; nothing applied");
        return false;
    }
    for (size_t i = 0; i < flags_.size() && i < b.flags.size(); ++i) flags_[i] = b.flags[i];
    itemOrder_.clear();
    for (size_t i = 0; i < items_.size(); ++i) {
        items_[i] = i < b.items.size() && b.items[i];
        if (items_[i]) itemOrder_.push_back(int16_t(i));
    }
    heldItem_ = has(Feature::cheatHandAsItem) ? -1 : b.hand;
    if (heldItem_ >= 0 && size_t(heldItem_) < items_.size() && items_[size_t(heldItem_)]) {
        items_[size_t(heldItem_)] = false;
        itemOrder_.erase(std::remove(itemOrder_.begin(), itemOrder_.end(), heldItem_), itemOrder_.end());
    }
    timers_ = b.timers;
    playerMinutes_ = b.minutes;
    difficulty_ = b.difficulty;
    if (!keptTextOf("hints left").empty() || b.hints != std::array<int32_t, 3>{}) {
        keptText("hints left") = std::to_string(b.hints[0]) + " " + std::to_string(b.hints[1]) + " " + std::to_string(b.hints[2]);
    }
    if (b.slider.empty()) forgetText("slider board");
    else keptText("slider board") = b.slider;
    if (b.values.size() == values_.size()) values_ = b.values;
    if (b.resources.size() == resourceValues_.size()) resourceValues_ = b.resources;
    if (has(Feature::cheatLogicMarks)) {
        replyMarks_ = b.logic;
        replyMarkMs_ = b.logicMs;
    }
    sceneCounts_ = b.sceneCounts;
    // (Games 3 and 6: the apply sets the movement setting off when flag 1033 is 1, on otherwise; games 1 and 2 the same
    // from flag 43 (game 2: 33) set, kept as 2 there; V01 from flag 101 at 2.)
    if (const int16_t movement = int16_t(layout(Layout::movementFlag)); movement != 0) {
        movementOff_ = flagValue(movement) == layout(Layout::movementOffValue);
    }
    if (has(Feature::recordLists)) runLists();
    // (Game 16: the playing character set to the buffer's when it differs and is below 10, the
    // buffer's hand then given to the character now played, and the scene changed when Restart is set or the buffer's
    // scene is another than the current one.)
    if (has(Feature::cheatSheetPerCharacter)) {
        // (The other characters' amounts back into their places, before the switch takes up the one now played.)
        for (const auto& [character, amounts] : b.otherResources) {
            if (character != player_) storeOf(character).resources = amounts;
        }
        if (b.character != player_ && b.character < 10) changePlayerCharacter(b.character);
        heldItem_ = b.hand;
    }
    if ((b.restart || (has(Feature::cheatSheetPerCharacter) && b.scene != current_.scene)) && b.scene != kNoScene) {
        SceneChange to;
        to.scene = b.scene;
        to.frame = b.frame;
        to.verticalOffset = has(Feature::cheatSheetPerCharacter) ? 0 : b.top;
        if (has(Feature::scenePalettes)) {
            to.paletteIndex = b.paletteIndex;  // (game V01: the scene entered with the buffer's palette index)
            to.appliesPalette = true;
        }
        changeScene(to);
    }
    log("cheat sheet: the buffer applied");
    return true;
}

// The cheat file in Krolmeister's own form: a mark, then the buffer's fields (Restart is not kept, as the original's).
Bytes Engine::cheatBufferBytes() const {
    const CheatBuffer& b = cheatBuffer_;
    Bytes out;
    const auto put = [&](uint32_t v) {
        for (int k = 0; k < 4; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    const auto putText = [&](const std::string& s) {
        put(uint32_t(s.size()));
        out.insert(out.end(), s.begin(), s.end());
    };
    putText("krolmeister cheat 1");
    put(b.scene);
    put(b.frame);
    put(b.top);
    put(b.difficulty);
    put(b.minutes);
    put(b.character);
    put(uint32_t(b.flags.size()));
    for (uint8_t f : b.flags) out.push_back(f);
    put(uint32_t(b.items.size()));
    for (bool i : b.items) out.push_back(i ? 1 : 0);
    put(uint32_t(int32_t(b.hand)));
    for (uint8_t l : b.logic) out.push_back(l);
    for (const Timer& t : b.timers) {
        out.push_back(t.state);
        put(t.elapsedMs);
        out.push_back(t.fired ? 1 : 0);
        put(t.targetMs);
        put(uint32_t(t.alarms.size()));
        for (const Timer::Alarm& a : t.alarms) {
            put(a.atMs);
            out.push_back(uint8_t((a.clears ? 1 : 0) | (a.fired ? 2 : 0) | (a.set ? 0 : 4)));
        }
    }
    for (int32_t h : b.hints) put(uint32_t(h));
    putText(b.slider);
    put(uint32_t(b.values.size()));
    for (double v : b.values) {
        uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        put(uint32_t(bits));
        put(uint32_t(bits >> 32));
    }
    put(uint32_t(b.sceneCounts.size()));
    for (const auto& [scene, count] : b.sceneCounts) {
        put(scene);
        put(count);
    }
    // (Added after the first files: the resource amounts. A file without them leaves the game's as they are.)
    put(uint32_t(b.resources.size()));
    for (double v : b.resources) {
        uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        put(uint32_t(bits));
        put(uint32_t(bits >> 32));
    }
    // (Added after those: game 16's other characters' amounts, each its character, its count and its amounts.)
    put(uint32_t(b.otherResources.size()));
    for (const auto& [character, amounts] : b.otherResources) {
        put(character);
        put(uint32_t(amounts.size()));
        for (double v : amounts) {
            uint64_t bits = 0;
            std::memcpy(&bits, &v, sizeof bits);
            put(uint32_t(bits));
            put(uint32_t(bits >> 32));
        }
    }
    // (Added after those: game V01's palette index.)
    put(b.paletteIndex);
    return out;
}

bool Engine::readCheatBuffer(const Bytes& in) {
    size_t at = 0;
    bool good = true;
    const auto get = [&]() -> uint32_t {
        if (at + 4 > in.size()) {
            good = false;
            return 0;
        }
        const uint32_t v = uint32_t(in[at]) | (uint32_t(in[at + 1]) << 8) | (uint32_t(in[at + 2]) << 16) | (uint32_t(in[at + 3]) << 24);
        at += 4;
        return v;
    };
    const auto byte = [&]() -> uint8_t {
        if (at >= in.size()) {
            good = false;
            return 0;
        }
        return in[at++];
    };
    const auto getText = [&]() {
        const uint32_t n = get();
        if (!good || n > in.size() - at) {
            good = false;
            return std::string();
        }
        std::string s(in.begin() + std::ptrdiff_t(at), in.begin() + std::ptrdiff_t(at + n));
        at += n;
        return s;
    };
    if (getText() != "krolmeister cheat 1") return false;
    CheatBuffer b;
    b.scene = uint16_t(get());
    b.frame = uint16_t(get());
    b.top = uint16_t(get());
    b.difficulty = uint16_t(get());
    b.minutes = get();
    b.character = uint8_t(get());
    b.flags.resize(std::min<uint32_t>(get(), 1u << 20));
    for (uint8_t& f : b.flags) f = byte();
    const uint32_t items = std::min<uint32_t>(get(), 1u << 20);
    for (uint32_t i = 0; i < items; ++i) b.items.push_back(byte() != 0);
    b.hand = int16_t(int32_t(get()));
    for (uint8_t& l : b.logic) l = byte();
    b.timers = timers_;  // (what the file does not keep of a timer, its sounds and flags, stays the game's)
    for (Timer& t : b.timers) {
        t.state = byte();
        t.elapsedMs = get();
        t.fired = byte() != 0;
        t.targetMs = get();
        const uint32_t alarms = std::min<uint32_t>(get(), 4096);
        t.alarms.resize(std::max<size_t>(t.alarms.size(), alarms));
        for (uint32_t k = 0; k < alarms; ++k) {
            t.alarms[k].atMs = get();
            const uint8_t marks = byte();
            t.alarms[k].clears = (marks & 1) != 0;
            t.alarms[k].fired = (marks & 2) != 0;
            t.alarms[k].set = (marks & 4) == 0;
        }
    }
    for (int32_t& h : b.hints) h = int32_t(get());
    b.slider = getText();
    b.values.resize(std::min<uint32_t>(get(), 1u << 20));
    for (double& v : b.values) {
        const uint64_t low = get(), high = get();
        const uint64_t bits = low | (high << 32);
        std::memcpy(&v, &bits, sizeof v);
    }
    const uint32_t counts = std::min<uint32_t>(get(), 1u << 20);
    for (uint32_t i = 0; i < counts && good; ++i) {
        const uint16_t scene = uint16_t(get());
        b.sceneCounts[scene] = get();
    }
    if (!good) return false;
    b.resources = resourceValues_;
    if (at < in.size()) {
        const uint32_t n = std::min<uint32_t>(get(), 64);
        std::vector<double> resources(n);
        for (double& v : resources) {
            const uint64_t low = get(), high = get();
            const uint64_t bits = low | (high << 32);
            std::memcpy(&v, &bits, sizeof v);
        }
        if (good) b.resources = resources;
    }
    if (good && at < in.size()) {
        const uint32_t characters = std::min<uint32_t>(get(), 16);
        for (uint32_t i = 0; i < characters && good; ++i) {
            const uint8_t character = uint8_t(get());
            std::vector<double> amounts(std::min<uint32_t>(get(), 64));
            for (double& v : amounts) {
                const uint64_t low = get(), high = get();
                const uint64_t bits = low | (high << 32);
                std::memcpy(&v, &bits, sizeof v);
            }
            if (good) b.otherResources[character] = amounts;
        }
    }
    if (good && at < in.size()) {
        const uint16_t palette = uint16_t(get());
        if (good) b.paletteIndex = palette;
    }
    cheatBuffer_ = b;
    return true;
}

namespace {
std::string cheatStoreName(const std::string& file) { return std::string(kNamedSavePrefix) + file; }
}  // namespace

// The cheat file read into the buffer; false when there is none (games 1 to 15: the save folder's file the boot names;
// 16: the original's cheat game).
bool Engine::loadCheatFile() {
    const std::string file = has(Feature::cheatSheetPerCharacter) ? placedText("cheat-sheet", "cheat_game") : cheatFile_;
    Bytes kept;
    if (file.empty() || !saves_ || !saves_->read(cheatStoreName(file), kept) || !readCheatBuffer(kept)) return false;
    cheatBuffer_.restart = true;
    log("cheat file read: " + file);
    return true;
}

void Engine::saveCheatFile() {
    const std::string file = has(Feature::cheatSheetPerCharacter) ? placedText("cheat-sheet", "cheat_game") : cheatFile_;
    if (file.empty() || !saves_) return;
    saves_->write(cheatStoreName(file), cheatBufferBytes());
    log("cheat file kept: " + file);
}

// ── the sheet ──

void Engine::openDevSheet(int set) {
    devPages_.clear();
    for (const uint16_t resource : sheetPages(SheetPages(layout(Layout::sheetPages)), set)) {
        DialogPage page;
        page.resource = resource;
        if (parseDialog(placedText("cheat-dialogs", "d" + std::to_string(resource)), page)) devPages_.push_back(page);
    }
    if (devPages_.empty()) {
        log("cheat sheet: the package holds none of its pages");
        return;
    }
    if (flagNames_.empty()) readFlagNames();  // (games 12 to 16: the Events page's names)
    const CheatSheetForm form = cheatForm();
    const char* title = form != CheatSheetForm::liveEditsTitledBySet || set == 0 ? "title" : has(Feature::devEventsSheet) ? "title_events"
                        : set == 1 ? "title_events1" : set == 2 ? "title_events2" : "title_events3";
    devTitle_ = placedText("cheat-sheet", title);
    devSet_ = set;
    devPage_ = 0;
    devBox_ = -1;
    devFocus_ = 0;
    devTyped_.clear();
    devSearch_.clear();
    devMessage_.clear();
    devListTop_ = 0;
    devListTops_.clear();
    devChoices_.clear();  // (games 12 to 16: the set-up sets every filter to "All")
    devOpenChoice_ = 0;
    devValuesFirst_ = devFloatsFirst_ = 0;
    devSpinHeld_ = 0;
    devTimer_ = has(Feature::cheatTimer) ? cheatTimer_ : 0;
    devTrigger_ = 0;
    // (Step 0 resets the buffer; in games 6 to 16 the General page's set-up reloads the game's state.)
    resetCheatBuffer();
    if (!isAnyOf(form, {CheatSheetForm::liveEditsTitledBySet, CheatSheetForm::liveEdits})) reloadCheatBuffer();
    devSheetOpen_ = true;
    mixer_.setPaused(true);
    log("cheat sheet: open");
}

void Engine::closeDevSheet(bool apply) {
    if (!devSheetOpen_) return;
    const CheatSheetForm form = cheatForm();
    // (OK applies in games 6 to 16, nothing in 1 to 5; game 16's sheet stays when its apply finds no such scene.)
    if (apply && !isAnyOf(form, {CheatSheetForm::liveEditsTitledBySet, CheatSheetForm::liveEdits}) && !applyCheatBuffer()) return;
    devSheetOpen_ = false;
    devPages_.clear();
    mixer_.setPaused(false);
    log("cheat sheet: shut");
}

// The lines of a choice of games 12 to 16's Events page (1442 the main list's, 1443 to 1445 the class lists'), from
// the dialog's init data (the package's): entries of a control's number, a message, a length and a line.
std::vector<std::string> Engine::devChoiceLines(uint16_t id) {
    const std::string b = placedText("cheat-dialogs", "i188");
    std::vector<std::string> out;
    size_t o = 0;
    while (o + 8 <= b.size()) {
        const uint16_t control = uint16_t(uint8_t(b[o]) | (uint8_t(b[o + 1]) << 8));
        if (control == 0) break;
        const uint32_t length = uint32_t(uint8_t(b[o + 4])) | (uint32_t(uint8_t(b[o + 5])) << 8) | (uint32_t(uint8_t(b[o + 6])) << 16) |
                                (uint32_t(uint8_t(b[o + 7])) << 24);
        o += 8;
        if (length > b.size() - o) break;
        if (control == id) out.push_back(std::string(b.c_str() + o, strnlen(b.c_str() + o, length)));
        o += length;
    }
    return out;
}

// The flags a list of games 12 to 16's Events page shows, with their lines: a line goes in when
// its list's choice is "All" (any line but the original's "False" and "True"), "False" with the flag not set or "True"
// with it set. The main list (1390): every EVNT name from its fourth letter, then (games 12 to 14) the awards'
// generated names "Meta_Award0" to "Meta_Award20" (flags 1512 to 1532) and the timers' "Timer0" to "Timer10" (1100 to
// 1110; games 14 to 16 to "Timer20", 1120), less the lines not holding the search's text (its spaces taken as "_").
// The class lists: 1394 "Generic0".. (flags 1010 to 1040; 1060 in games 15 and 16), 1393 "Empty0".. (1559 to 1658)
// and 1392 "Said_Comment0".. (1533 to 1558), the last two in games 12 to 14 only; not searched. The choice 1443 filters
// 1394, 1444 1393 and 1445 1392, as the page's data exchange pairs their fields.
std::vector<std::pair<int16_t, std::string>> Engine::devClassLines(uint16_t id) const {
    Engine& self = const_cast<Engine&>(*this);
    std::vector<std::pair<int16_t, std::string>> out;
    const uint16_t choice = id == 1390 ? 1442 : id == 1394 ? 1443 : id == 1393 ? 1444 : 1445;
    std::string chosen;
    if (const auto at = devChoices_.find(choice); at != devChoices_.end()) {
        const std::vector<std::string> lines = self.devChoiceLines(choice);
        if (at->second >= 0 && size_t(at->second) < lines.size()) chosen = lines[size_t(at->second)];
    }
    const std::string notSet = self.placedText("cheat-sheet", "false"), set = self.placedText("cheat-sheet", "true");
    const auto add = [&](int16_t label, const std::string& line) {
        const int32_t index = flagIndex(label);
        const bool on = index >= 0 && size_t(index) < cheatBuffer_.flags.size() && cheatBuffer_.flags[size_t(index)] != 0;
        if (!chosen.empty() && chosen == notSet && on) return;
        if (!chosen.empty() && chosen == set && !on) return;
        out.emplace_back(label, line);
    };
    const auto generated = [&](const char* word, int first, int last) {
        const std::string base = self.placedText("cheat-sheet", word);
        if (base.empty()) return;
        for (int n = first; n <= last; ++n) add(int16_t(n), base + std::to_string(n - first));
    };
    if (id == 1390) {
        for (const auto& [label, name] : flagNames_) add(label, name.size() > 3 ? name.substr(3) : std::string());
        if (has(Feature::devEventsAwardClasses)) generated("meta_award", 1512, 1532);
        generated("timer", 1100, has(Feature::devTwentyTimerLabels) ? 1120 : 1110);
        std::string search = devSearch_;
        std::replace(search.begin(), search.end(), ' ', '_');
        if (!search.empty()) {
            const std::string low = lowerAscii(search);
            out.erase(std::remove_if(out.begin(), out.end(), [&](const auto& line) { return lowerAscii(line.second).find(low) == std::string::npos; }),
                      out.end());
        }
    } else if (id == 1394) {
        generated("generic", 1010, has(Feature::devLongGenericLabels) ? 1060 : 1040);
    } else if (id == 1393 && has(Feature::devEventsAwardClasses)) {
        generated("empty", 1559, 1658);
    } else if (id == 1392 && has(Feature::devEventsAwardClasses)) {
        generated("said_comment", 1533, 1558);
    }
    return out;
}

std::vector<std::pair<int16_t, std::string>> Engine::devFlagLines() const { return devClassLines(1390); }

// The lines of a list of the sheet (the inventory cursor, the Events page's flag lists, the Values page's index lists).
std::vector<std::string> Engine::devListLines(const DialogPage& page, uint16_t id) const {
    Engine& self = const_cast<Engine&>(*this);
    std::vector<std::string> rows;
    if (page.resource == 135 && id == 1379) {
        rows.push_back(self.placedText("cheat-sheet", "none"));
        for (const ItemInfo& item : boot_.items) rows.push_back(item.name);
    } else if (page.resource == 188 && id >= 1390 && id <= 1394 && id != 1391) {
        for (const auto& [label, name] : devClassLines(id)) {
            const int32_t index = flagIndex(label);
            const bool set = index >= 0 && size_t(index) < cheatBuffer_.flags.size() && cheatBuffer_.flags[size_t(index)] != 0;
            rows.push_back((set ? "[x] " : "[ ] ") + name);
        }
    } else if (page.resource == 187 && (id == 1443 || id == 1445 || id == 1446)) {
        // (Games 12 to 15: 1443 "Table_Index_1" to "Table_Index_99" and a last line for
        // the second chances' count; 1445 "Combo_Index_1" to "Combo_Index_10"; 1446 "Resource_1" to "Resource_5".
        // Game 16: 1443 the second chances' line, the current day's, then "Table_Index_0" to
        // "Table_Index_99", the values -2, -1 and 0 to 99 of its table; 1446 as 12's; no 1445.)
        const char* form = id == 1443 ? "table_line" : id == 1445 ? "combo_line" : "resource_line";
        const bool dayRows = has(Feature::cheatSheetPerCharacter) && id == 1443;
        const int from = dayRows ? 0 : 1, to = id == 1443 ? 99 : id == 1445 ? 10 : 5;
        const std::string line = self.placedText("cheat-sheet", form);
        if (line.empty()) return rows;
        if (dayRows) {
            rows.push_back(self.placedText("cheat-sheet", "second_chance"));
            rows.push_back(self.placedText("cheat-sheet", "current_day"));
        }
        for (int n = from; n <= to; ++n) rows.push_back(Engine::fillForm(line, {uint32_t(n)}, {}));
        if (id == 1443 && !dayRows) rows.push_back(self.placedText("cheat-sheet", "second_chance"));
    }
    return rows;
}

// The item an Inventory box stands for: games 1 to 5 its number less 1001; games 6 to 16 its
// place among the page's item boxes by number, 1037 and 1038 trading places where both are there (game 16's 58 traced
// pair by pair).
int Engine::devItemOf(const DialogPage& page, uint16_t id) const {
    if (id < 1001 || id >= 1379) return -1;
    if (has(Feature::devItemsByNumber)) return int(id) - 1001;
    std::vector<uint16_t> ids;
    for (const DialogControl& c : page.controls) {
        if (c.kind == kCheck && c.id >= 1001 && c.id < 1379) ids.push_back(c.id);
    }
    std::sort(ids.begin(), ids.end());
    const bool both = std::find(ids.begin(), ids.end(), 1037) != ids.end() && std::find(ids.begin(), ids.end(), 1038) != ids.end();
    if (both && id == 1037) id = 1038;
    else if (both && id == 1038) id = 1037;
    const auto at = std::find(ids.begin(), ids.end(), id);
    return at == ids.end() ? -1 : int(at - ids.begin());
}

// The value a box of the Variable Table (games 8 to 11) or the Values page (12 to 16) edits, in the buffer:
// game 8 its order among the page's boxes (20 words, then 20 floats); games 9 to 11 boxes 0 to 19 the words 0 to 19,
// 20 to 29 the floats (Krolmeister's values 30 to 39), 30 to 39 the words 20 to 29; games 12 to 16 by the box: a
// word box k the word at the first window's index plus k, a float box k the float at the second's plus k (values 100
// on), a double box k the resource amount k (game 16: of the buffer's character).
double* Engine::devValueSlot(const DialogPage& page, const DialogControl& c, bool storing) {
    CheatBuffer& b = cheatBuffer_;
    if (page.resource != 187 || c.kind != kEdit) return nullptr;
    size_t slot = 0;
    if (has(Feature::cheatSheetPerCharacter)) {
        // (Game 16: a word box k the value first + k - 2 of its table, -2 the second chances' count; -1,
        // the current day, has no place of its own here; the five boxes the resources. A resource box
        // edits the buffer character's amount: the one played, the game's; another, that character's own place in the
        // original's table (its key from the character and the box), shown 0 while not in the table and put there when
        // stored.)
        if (const int k = boxIndex(kValueWordBoxes, c.id); k >= 0) {
            const int key = devValuesFirst_ + k - 2;
            if (key == -2) return b.values.size() > kValueCount + 1 ? &b.values[kValueCount + 1] : nullptr;
            if (key < 0 || size_t(key) >= kValueCount) return nullptr;
            slot = size_t(key);
        } else if (const int d = boxIndex(kValueDoubleBoxes, c.id); d >= 0) {
            if (b.character == player_) return size_t(d) < b.resources.size() ? &b.resources[size_t(d)] : nullptr;
            auto other = b.otherResources.find(b.character);
            if (other == b.otherResources.end()) {
                static double none;
                none = 0.0;
                if (!storing) return &none;
                other = b.otherResources.emplace(b.character, std::vector<double>()).first;
            }
            if (other->second.size() < resourceValues_.size()) other->second.resize(resourceValues_.size(), 0.0);
            return size_t(d) < other->second.size() ? &other->second[size_t(d)] : nullptr;
        } else {
            return nullptr;
        }
    } else if (has(Feature::devValuesByWindow)) {
        if (const int k = boxIndex(kValueWordBoxes, c.id); k >= 0) {
            slot = size_t(devValuesFirst_ + k);
        } else if (const int f = boxIndex(kValueFloatBoxes, c.id); f >= 0) {
            slot = size_t(100 + devFloatsFirst_ + f);
        } else if (const int d = boxIndex(kValueDoubleBoxes, c.id); d >= 0) {
            return size_t(d) < b.resources.size() ? &b.resources[size_t(d)] : nullptr;
        } else {
            return nullptr;
        }
    } else {
        size_t order = 0;
        for (const DialogControl& other : page.controls) {
            if (&other == &c || other.id == c.id) break;
            if (other.kind == kEdit) ++order;
        }
        const bool between = has(Feature::devValuesFloatsBetween);
        slot = between && order >= 20 && order < 30 ? order + 10 : between && order >= 30 && order < 40 ? order - 10 : order;
    }
    return slot < b.values.size() ? &b.values[slot] : nullptr;
}

// A step of a spin: 1385 the timer (0 to 9; 0 to 19 from game 14), shared with the T key, and in
// games 12 to 16 the trigger back to 0; 1386 the trigger, 0 to 19; each going round.
void Engine::devSpin(uint16_t id, int step) {
    if (id == 1385) {
        const int count = has(Feature::cheatTwentyTimers) ? 20 : 10;
        devTimer_ = (devTimer_ + step + count) % count;
        cheatTimer_ = devTimer_;
        if (has(Feature::cheatTriggerReset)) devTrigger_ = 0;
    } else if (id == 1386) {
        devTrigger_ = (devTrigger_ + step + 20) % 20;
    }
}

namespace {
uint32_t hoursOf(uint32_t ms) { return ms / 3600000; }
uint32_t minutesOf(uint32_t ms) { return ms / 60000 % 60; }
uint32_t secondsOf(uint32_t ms) { return ms / 1000 % 60; }
}  // namespace

// What an edit box shows of the buffer.
std::string Engine::devShown(const DialogPage& page, const DialogControl& c) const {
    const CheatBuffer& b = cheatBuffer_;
    const CheatSheetForm form = cheatForm();
    const bool timers = isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms});
    const Timer& t = b.timers[size_t(timers ? devTimer_ : 0) % b.timers.size()];
    const Timer::Alarm* alarm = size_t(devTrigger_) < t.alarms.size() ? &t.alarms[size_t(devTrigger_)] : nullptr;
    const uint32_t trigger = form == CheatSheetForm::oneTargetPerTimer ? t.targetMs : alarm ? alarm->atMs : 0;
    if (page.resource == 136) {
        switch (c.id) {
            case 1006: return std::to_string(b.scene);
            case 1007: return std::to_string(b.frame);
            case 1008: return std::to_string(b.top);
            case 1009: return has(Feature::scenePalettes) ? std::to_string(b.paletteIndex) : std::string();
            case 1012: return std::to_string(b.minutes / 1440);
            case 1011: return std::to_string(b.minutes / 60 % 24);
            case 1010: return std::to_string(b.minutes % 60);
            case 1016: return std::to_string(b.difficulty);
            case 1014: return std::to_string(hoursOf(t.elapsedMs));
            case 1013: return std::to_string(minutesOf(t.elapsedMs));
            case 1015: return std::to_string(secondsOf(t.elapsedMs));
            case 1017: return timers ? std::string() : std::to_string(b.hints[0]);
            case 1018: return timers ? std::string() : std::to_string(b.hints[1]);
            case 1019: return timers ? std::string() : std::to_string(b.hints[2]);
            case 1021: return timers ? std::to_string(hoursOf(trigger)) : std::string();
            case 1020: return timers ? std::to_string(minutesOf(trigger)) : std::string();
            case 1022: return timers ? std::to_string(secondsOf(trigger)) : std::string();
            default: return {};
        }
    }
    // (The slider's tiles: each edit box of the page in its order. The Values boxes: see devValueSlot.)
    size_t order = 0;
    for (const DialogControl& other : page.controls) {
        if (&other == &c) break;
        if (other.kind == kEdit) ++order;
    }
    if (page.resource == 152) {
        std::istringstream tiles(b.slider);
        int32_t v = 0;
        for (size_t i = 0; i <= order; ++i) {
            if (!(tiles >> v)) return {};
        }
        return std::to_string(v);
    }
    if (has(Feature::cheatSheetPerCharacter) && page.resource == 187) {
        // (Game 16: each shown as a whole number, a value not yet in the table as 0; the current day as the value's
        // last write and the midnights since, from the buffer's clock (see Engine::value).)
        const int k = boxIndex(kValueWordBoxes, c.id);
        if (k >= 0 && devValuesFirst_ + k - 2 == -1) {
            const bool counted = boot_.endOfDayFlag == kNoFlag && b.values.size() > kValueCount;
            return std::to_string(counted ? int64_t(b.values[kValueCount]) + int64_t(b.minutes / 1440) : 0);
        }
        const double* slot = const_cast<Engine*>(this)->devValueSlot(page, c);
        return slot ? std::to_string(int64_t(*slot)) : std::string();
    }
    if (const double* slot = const_cast<Engine*>(this)->devValueSlot(page, c)) {
        const double v = *slot;
        if (v == kNoValue) return const_cast<Engine*>(this)->placedText("cheat-sheet", "no_value");
        char text[32];
        std::snprintf(text, sizeof text, "%g", v);
        return text;
    }
    if (page.resource == 188 && c.id == 1391) return devSearch_;
    return {};
}

// What a check box or a choice shows of the buffer.
bool Engine::devChecked(const DialogPage& page, const DialogControl& c) const {
    const CheatBuffer& b = cheatBuffer_;
    const CheatSheetForm form = cheatForm();
    const uint8_t on = has(Feature::twoValuedFlags) ? 2 : 1;
    const Timer& t = b.timers[size_t(isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms}) ? devTimer_ : 0) % b.timers.size()];
    const Timer::Alarm* alarm = size_t(devTrigger_) < t.alarms.size() ? &t.alarms[size_t(devTrigger_)] : nullptr;
    if (page.resource == 136) {
        switch (c.id) {
            case 1041: return b.restart;
            case 1141: return isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms}) ? t.state == Timer::kRunning : t.counting();
            case 1142: return isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms}) && t.state == Timer::kOff;
            case 1143: return isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms}) && t.state == Timer::kHeld;
            case 1144: return form == CheatSheetForm::oneTargetPerTimer ? t.state == Timer::kFireAndClear : alarm && alarm->set && alarm->clears;
            case 1145: return form == CheatSheetForm::oneTargetPerTimer ? t.state == Timer::kFireAndRun : alarm && alarm->set && !alarm->clears;
            case 1146: return form == CheatSheetForm::oneTargetPerTimer ? t.fired : alarm && alarm->fired;
            case 1039: return b.character == 0;
            case 1445: return b.character == 1;
            case 1446: return b.character == 2;
            default: return false;
        }
    }
    if (page.resource == 135 && c.id >= 1001 && c.id < 1379) {
        const int item = devItemOf(page, c.id);
        return item >= 0 && size_t(item) < b.items.size() && b.items[size_t(item)];
    }
    if (page.resource == 138 && c.id >= 1007 && c.id <= 1036) return b.logic[size_t(c.id - 1007)] == on;
    if (page.resource == 152 && c.id == 1207) return !b.slider.empty();
    if (page.resource == 161 && c.id >= 1020 && c.id <= 1043) {
        const size_t flag = size_t(devBox_ * 24 + (c.id - 1020));
        return flag < b.flags.size() && b.flags[flag] == on;
    }
    if (eventsPage(page.resource)) {
        const int flag = std::atoi(c.text.c_str());
        return flag >= 0 && size_t(flag) < b.flags.size() && b.flags[size_t(flag)] == on && !c.text.empty() && c.text[0] >= '0' && c.text[0] <= '9';
    }
    return false;
}

// A number typed into an edit box, stored in the buffer as the box's handler does on losing focus.
void Engine::devStore(const DialogPage& page, uint16_t id, const std::string& typed) {
    CheatBuffer& b = cheatBuffer_;
    const CheatSheetForm form = cheatForm();
    const int32_t n = std::atoi(typed.c_str());
    const uint32_t un = uint32_t(std::max(n, 0));
    Timer& t = b.timers[size_t(isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms}) ? devTimer_ : 0) % b.timers.size()];
    const auto setTime = [](uint32_t& ms, int part, uint32_t v) {
        uint32_t h = hoursOf(ms), m = minutesOf(ms), s = secondsOf(ms);
        (part == 0 ? h : part == 1 ? m : s) = v;
        ms = h * 3600000 + m * 60000 + s * 1000;
    };
    if (page.resource == 136) {
        uint32_t* trigger = nullptr;
        if (form == CheatSheetForm::oneTargetPerTimer) trigger = &t.targetMs;
        else if (form == CheatSheetForm::timerAlarms) {
            // (An empty trigger given a time stays of no kind, acting never, until Stop or Continue is pressed.)
            Timer::Alarm unset;
            unset.set = false;
            if (size_t(devTrigger_) >= t.alarms.size()) t.alarms.resize(size_t(devTrigger_) + 1, unset);
            trigger = &t.alarms[size_t(devTrigger_)].atMs;
        }
        switch (id) {
            case 1006: b.scene = uint16_t(un); break;
            case 1007: b.frame = uint16_t(un); break;
            case 1008: b.top = uint16_t(un); break;
            case 1009: if (has(Feature::scenePalettes)) b.paletteIndex = uint16_t(un); break;
            case 1012: b.minutes = un * 1440 + b.minutes % 1440; break;
            case 1011: b.minutes = b.minutes / 1440 * 1440 + un * 60 + b.minutes % 60; break;
            case 1010: b.minutes = b.minutes / 60 * 60 + un; break;
            case 1016: b.difficulty = uint16_t(un); break;
            case 1014: setTime(t.elapsedMs, 0, un); break;
            case 1013: setTime(t.elapsedMs, 1, un); break;
            case 1015: setTime(t.elapsedMs, 2, un); break;
            case 1017: if (!isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms})) b.hints[0] = n; break;
            case 1018: if (!isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms})) b.hints[1] = n; break;
            case 1019: if (!isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms})) b.hints[2] = n; break;
            case 1021: if (trigger) setTime(*trigger, 0, un); break;
            case 1020: if (trigger) setTime(*trigger, 1, un); break;
            case 1022: if (trigger) setTime(*trigger, 2, un); break;
            default: break;
        }
        return;
    }
    const DialogControl* box = nullptr;
    size_t order = 0;
    for (const DialogControl& c : page.controls) {
        if (c.id == id && c.kind == kEdit) {
            box = &c;
            break;
        }
        if (c.kind == kEdit) ++order;
    }
    if (!box) return;
    if (page.resource == 152) {
        std::vector<int32_t> tiles;
        std::istringstream in(b.slider.empty() ? std::string() : b.slider);
        for (int32_t v = 0; in >> v;) tiles.push_back(v);
        tiles.resize(std::max<size_t>(tiles.size(), 36), -1);
        if (order < tiles.size()) tiles[order] = n;
        std::string out;
        for (int32_t v : tiles) out += (out.empty() ? "" : " ") + std::to_string(v);
        b.slider = out;
    } else if (page.resource == 187) {
        // (Game 8, as released: the "2nd Chance Cnt" box (1046) shows word 19, but its handler reads the box
        // of float 19 (1066) and stores that box's text into float 19, so what is typed into it changes nothing.)
        std::string text = typed;
        const DialogControl* into = box;
        if (has(Feature::devFloatBoxMisrouted) && id == 1046) {
            into = nullptr;
            for (const DialogControl& c : page.controls) {
                if (c.id == 1066 && c.kind == kEdit) into = &c;
            }
            if (!into) return;
            text = devShown(page, *into);
        }
        // (A box reading the mark of a value never set is not stored.)
        if (has(Feature::cheatSheetPerCharacter)) {
            // (Game 16: the text taken as a whole number; the current day sets the value's lead on the
            // buffer's midnights; a resource no more than the most its boot record allows.)
            if (text == placedText("cheat-sheet", "no_value")) return;
            const int whole = std::atoi(text.c_str());
            const int k = boxIndex(kValueWordBoxes, id);
            if (k >= 0 && devValuesFirst_ + k - 2 == -1) {
                if (boot_.endOfDayFlag == kNoFlag && b.values.size() > kValueCount) b.values[kValueCount] = double(whole) - double(b.minutes / 1440);
                return;
            }
            double* slot = devValueSlot(page, *into, true);
            if (!slot) return;
            const int d = boxIndex(kValueDoubleBoxes, id);
            const int most = d >= 0 && size_t(d) < boot_.resources.size() ? int(int16_t(boot_.resources[size_t(d)].most)) : 0x7FFFFFFF;
            *slot = double(std::min(whole, most));
            return;
        }
        double* slot = devValueSlot(page, *into);
        if (slot && text != placedText("cheat-sheet", "no_value")) *slot = std::atof(text.c_str());
    }
}

void Engine::devControlClicked(const DialogPage& page, const DialogControl& c, int32_t x, int32_t y, const Rect& place) {
    CheatBuffer& b = cheatBuffer_;
    const CheatSheetForm form = cheatForm();
    const uint8_t on = has(Feature::twoValuedFlags) ? 2 : 1, off = has(Feature::twoValuedFlags) ? 1 : 0;
    Timer& t = b.timers[size_t(isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms}) ? devTimer_ : 0) % b.timers.size()];
    const auto alarm = [&]() -> Timer::Alarm& {
        Timer::Alarm unset;
        unset.set = false;
        if (size_t(devTrigger_) >= t.alarms.size()) t.alarms.resize(size_t(devTrigger_) + 1, unset);
        return t.alarms[size_t(devTrigger_)];
    };
    if (c.kind == kEdit) {
        devFocus_ = c.id;
        devTyped_ = devShown(page, c);
        return;
    }
    if (c.kind == kSpin) return;  // (stepped while pressed: see tickDevSheet)
    if (c.kind == kCombo) {
        // (A choice is a drop-down list in the original's dialog: a click opens its lines under it, a click
        // on one of them chooses it (see tickDevSheet).)
        if (!devChoiceLines(c.id).empty()) devOpenChoice_ = devOpenChoice_ == c.id ? 0 : c.id;
        return;
    }
    if (c.kind == kListBox) {
        const int total = int(devListLines(page, c.id).size());
        const int showing = std::max(1, place.height() / 16);
        int& top = devListTops_[c.id];
        if (x >= place.right - 12) {
            // (Krolmeister's scroll strip at the list's right: its upper half a page up, its lower half a page down.)
            const bool up = y < (place.top + place.bottom) / 2;
            top = std::clamp(top + (up ? -showing : showing), 0, std::max(0, total - showing));
            return;
        }
        const int32_t row = (y - place.top) / 16 + top;
        // (Games 12 to 16's Values page: a double click on 1443 or 1445 sets its window's first index to the list's top
        // line; the double click Windows' own, two clicks within 500 ms.)
        const bool twice = devLastClickId_ == c.id && devClockMs_ - devLastClickMs_ <= 500;
        devLastClickId_ = c.id;
        devLastClickMs_ = devClockMs_;
        if (page.resource == 187) {
            if (twice && c.id == 1443) devValuesFirst_ = top;
            if (twice && c.id == 1445) devFloatsFirst_ = top;
            return;
        }
        if (page.resource == 135 && c.id == 1379) {
            // (Row 0: no item in hand; row k: item k - 1 to the hand, its held mark cleared.)
            if (row == 0) b.hand = -1;
            else if (size_t(row - 1) < boot_.items.size()) {
                b.hand = int16_t(row - 1);
                if (size_t(row - 1) < b.items.size()) b.items[size_t(row - 1)] = false;
            }
        } else if (page.resource == 188 && c.id >= 1390 && c.id <= 1394 && c.id != 1391) {
            const auto lines = devClassLines(c.id);
            if (row >= 0 && size_t(row) < lines.size()) {
                const int32_t index = flagIndex(lines[size_t(row)].first);
                if (index >= 0 && size_t(index) < b.flags.size()) b.flags[size_t(index)] = b.flags[size_t(index)] ? 0 : 1;
            }
        }
        return;
    }
    // (Games 12 to 16's triggers are the timers' alarms: Stop gives the trigger the kind that
    // clears the timer, Continue the one that does not; game 16's Nancy 0, Frank 1, Joe 2 (item 4).)
    if (page.resource == 136) {
        switch (c.id) {
            case 1041: b.restart = !b.restart; return;
            case 1141:
                if (isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms})) t.state = Timer::kRunning;
                else t.state = t.counting() ? Timer::kOff : Timer::kRunning;
                return;
            case 1142: if (isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms})) t.state = Timer::kOff; return;
            case 1143: if (isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms})) t.state = Timer::kHeld; return;
            case 1144:
                if (form == CheatSheetForm::oneTargetPerTimer) t.state = Timer::kFireAndClear;
                else if (form == CheatSheetForm::timerAlarms) alarm().clears = alarm().set = true;
                return;
            case 1145:
                if (form == CheatSheetForm::oneTargetPerTimer) t.state = Timer::kFireAndRun;
                else if (form == CheatSheetForm::timerAlarms) {
                    alarm().clears = false;
                    alarm().set = true;
                }
                return;
            case 1146:
                if (form == CheatSheetForm::oneTargetPerTimer) t.fired = !t.fired;
                else if (form == CheatSheetForm::timerAlarms) alarm().fired = !alarm().fired;
                return;
            case 1039: b.character = 0; return;
            case 1445: b.character = 1; return;
            case 1446: b.character = 2; return;
            default: break;
        }
    }
    if (c.kind == kPush || c.kind == kCheck || c.kind == kRadio) {
        if (c.id == 1002 && (page.resource == 136 || eventsPage(page.resource))) {
            reloadCheatBuffer();
            return;
        }
        if (c.id == 1003 && (page.resource == 136 || eventsPage(page.resource))) {
            if (!loadCheatFile()) devMessage_ = placedText("cheat-sheet", "no_file");
            else if (has(Feature::cheatSheetPerCharacter)) applyCheatBuffer();  // (game 16: loaded and applied at once)
            return;
        }
        if (c.id == 1004 && (page.resource == 136 || eventsPage(page.resource))) {
            saveCheatFile();
            return;
        }
        if (c.id == 1005 && isAnyOf(form, {CheatSheetForm::liveEditsTitledBySet, CheatSheetForm::liveEdits}) && (page.resource == 136 || eventsPage(page.resource))) {
            applyCheatBuffer();
            return;
        }
        if (page.resource == 135 && c.id == 1157) {
            std::fill(b.items.begin(), b.items.end(), true);
            return;
        }
        if (page.resource == 135 && c.id == 1447) {
            std::fill(b.items.begin(), b.items.end(), false);
            return;
        }
        if (page.resource == 135 && c.id >= 1001 && c.id < 1379) {
            const int found = devItemOf(page, c.id);
            const size_t item = size_t(found < 0 ? 0 : found);
            if (found >= 0 && item < b.items.size()) {
                b.items[item] = !b.items[item];
                // (Form C: unmarking the item in hand empties the hand.)
                if (!b.items[item] && b.hand == int16_t(item) && form == CheatSheetForm::appliedOnOk) b.hand = -1;
            }
            return;
        }
        if (page.resource == 138 && c.id >= 1007 && c.id <= 1036) {
            uint8_t& l = b.logic[size_t(c.id - 1007)];
            l = l == on ? off : on;
            return;
        }
        if (page.resource == 152 && c.id == 1207) {
            // (Tried: the store kept, from the tiles shown; not tried: none.)
            if (!b.slider.empty()) b.slider.clear();
            else {
                std::string out;
                for (int i = 0; i < 36; ++i) out += (out.empty() ? "" : " ") + std::string("0");
                b.slider = out;
            }
            return;
        }
        if (page.resource == 160 && c.id >= 1380 && c.id < 1380 + 64) {
            devBox_ = c.id - 1380;  // (the events box 161 for this button's 24 flags)
            return;
        }
        if (page.resource == 161) {
            if (c.id == 1) {
                devBox_ = -1;
            } else if (c.id >= 1020 && c.id <= 1043) {
                const size_t flag = size_t(devBox_ * 24 + (c.id - 1020));
                if (flag < b.flags.size()) b.flags[flag] = b.flags[flag] == on ? off : on;
            }
            return;
        }
        if (page.resource == 188 && c.id == 1157) {
            devSearch_.clear();
            devListTops_.erase(1390);
            return;
        }
        if (eventsPage(page.resource) && !c.text.empty() && c.text[0] >= '0' && c.text[0] <= '9') {
            const size_t flag = size_t(std::atoi(c.text.c_str()));
            if (flag < b.flags.size()) b.flags[flag] = b.flags[flag] == on ? off : on;
        }
    }
}

namespace {
SheetLayout layOut(const Surface& out, int32_t width, int32_t height) {
    SheetLayout l;
    width = std::max(width, 1);
    height = std::max(height, 1);
    l.sx = std::min(1.5, double(out.width - 24) / width);
    l.sy = std::min(1.625, double(out.height - 96) / height);
    const int32_t w = int32_t(width * l.sx), h = int32_t(height * l.sy);
    const int32_t left = (out.width - w) / 2, top = (out.height - h - 84) / 2;
    l.frame = Rect{left - 8, top, left + w + 8, top + h + 84};
    l.tabs = Rect{left, top + 22, left + w, top + 44};
    l.page = Rect{left, top + 48, left + w, top + 48 + h};
    l.ok = Rect{left + w - 168, top + h + 54, left + w - 88, top + h + 78};
    l.cancel = Rect{left + w - 80, top + h + 54, left + w, top + h + 78};
    l.message = Rect{left + w / 2 - 180, top + h / 2, left + w / 2 + 180, top + h / 2 + 90};
    return l;
}
}  // namespace

// (While the sheet is up the game waits. A click on a tab shows its page; on a control, as its kind: a check box or a
// choice turns, a button acts, an edit box takes the keys (a click elsewhere or Enter stores it, as losing focus does),
// a list's line is chosen, a spin steps as it is pressed and again every 300 ms while held. OK and Cancel shut the
// sheet, OK applying in games 6 to 16; Escape cancels.)
void Engine::tickDevSheet(uint32_t deltaMs) {
    const bool released = pointerWasDown_ && !pointerDown_;
    const bool pressed = !pointerWasDown_ && pointerDown_;
    pointerWasDown_ = pointerDown_;
    rightWasDown_ = rightDown_;
    devClockMs_ += deltaMs;
    if (devPages_.empty()) {
        closeDevSheet(false);
        return;
    }
    devPage_ = std::clamp(devPage_, 0, int(devPages_.size()) - 1);
    const Surface& out = panels_.loaded() ? panelScreen_ : screen_;
    int32_t width = 0, height = 0;
    for (const DialogPage& p : devPages_) {
        width = std::max(width, p.width);
        height = std::max(height, p.height);
    }
    const SheetLayout l = layOut(out, width, height);
    const int32_t x = panels_.loaded() ? panelX_ : pointerX_, y = panels_.loaded() ? panelY_ : pointerY_;
    const DialogPage& page = devPages_[size_t(devPage_)];
    const auto commit = [&]() {
        if (devFocus_ != 0) devStore(page, devFocus_, devTyped_);
        devFocus_ = 0;
        devTyped_.clear();
    };
    // (A spin: a step as it is pressed, the right arrow up and the left down, and while
    // it is held one more each 300 ms (the original takes at most one step in 300 ms of the control's own repeat; the
    // control's speeding up after it is held long is Windows' and is not emulated). In games 12 to 16 the typed timer
    // fields are stored first; game 11 stores nothing.)
    if (!pointerDown_) devSpinHeld_ = 0;
    if (devMessage_.empty() && devBox_ < 0 && pointerDown_) {
        const DialogControl* spin = nullptr;
        Rect spinPlace;
        for (const DialogControl& c : page.controls) {
            const Rect at = l.place(c.at);
            if (c.kind == kSpin && at.contains(x, y)) {
                spin = &c;
                spinPlace = at;
            }
        }
        if (pressed && spin) {
            if (has(Feature::cheatSpinCommits)) commit();
            devSpinStep_ = x < (spinPlace.left + spinPlace.right) / 2 ? -1 : 1;
            devSpinHeld_ = spin->id;
            devSpinNextMs_ = devClockMs_ + 300;
            devSpin(spin->id, devSpinStep_);
        } else if (spin && spin->id == devSpinHeld_ && devClockMs_ >= devSpinNextMs_) {
            devSpinNextMs_ = devClockMs_ + 300;
            devSpin(spin->id, devSpinStep_);
        }
    }
    if (released && !devMessage_.empty()) {
        devMessage_.clear();  // (the message box's OK)
    } else if (released) {
        bool took = false;
        // (An open drop-down list takes the next click: on a line, that line is chosen; anywhere, the list shuts.)
        if (devOpenChoice_ != 0) {
            for (const DialogControl& c : page.controls) {
                if (c.id != devOpenChoice_ || c.kind != kCombo) continue;
                const Rect at = l.place(c.at);
                const int32_t below = std::min(at.bottom, at.top + 20);
                const int32_t count = int32_t(devChoiceLines(c.id).size());
                if (x >= at.left && x < at.right && y >= below && y < below + count * 16) {
                    devChoices_[c.id] = (y - below) / 16;
                    devListTops_.clear();
                }
            }
            devOpenChoice_ = 0;
            took = true;
        }
        for (size_t i = 0; i < devPages_.size() && !took; ++i) {
            const int32_t tabWidth = l.tabs.width() / int32_t(devPages_.size());
            const Rect tab{l.tabs.left + int32_t(i) * tabWidth, l.tabs.top, l.tabs.left + int32_t(i + 1) * tabWidth - 2, l.tabs.bottom};
            if (tab.contains(x, y)) {
                commit();
                devPage_ = int(i);
                devBox_ = -1;
                devListTop_ = 0;
                took = true;
            }
        }
        if (!took && l.ok.contains(x, y)) {
            commit();
            closeDevSheet(true);
            return;
        }
        if (!took && l.cancel.contains(x, y)) {
            closeDevSheet(false);
            return;
        }
        if (!took) {
            // (The events box, while up, takes every click.)
            const DialogPage* shown = &page;
            DialogPage box;
            if (devBox_ >= 0) {
                box.resource = 161;
                if (parseDialog(placedText("cheat-dialogs", "d161"), box)) shown = &box;
            }
            const DialogControl* hit = nullptr;
            Rect hitPlace;
            for (const DialogControl& c : shown->controls) {
                const Rect at = l.place(c.at);
                if (c.kind == kStatic || c.kind == kGroup || !devVisible(c) || !at.contains(x, y)) continue;
                hit = &c;
                hitPlace = at;
            }
            if (!hit || (hit->id != devFocus_ && hit->kind != kSpin)) commit();
            if (hit) devControlClicked(*shown, *hit, x, y, hitPlace);
        }
    }
    for (int k = takeKey(); k >= 0 && devSheetOpen_; k = takeKey()) {
        if (devFocus_ == 0) continue;
        if (k == 13) {
            commit();
        } else if (k == 8) {
            if (!devTyped_.empty()) devTyped_.pop_back();
        } else if (k >= 32 && k < 127 && devTyped_.size() < 32) {
            devTyped_ += char(k);
        }
        // (The Events page's search box filters the list at every change.)
        if (page.resource == 188 && devFocus_ == 1391) {
            devSearch_ = devTyped_;
            devListTops_.erase(1390);
        }
    }
    keyboardWanted_ = devSheetOpen_ && devFocus_ != 0;
    typingChars_.clear();
    plainKeysWanted_ = arrowsWanted_ = spaceWanted_ = false;
    keyCodesWanted_.reset();
    arrows_.clear();
    render();
}

void Engine::renderDevSheet() {
    if (!devSheetOpen_ || devPages_.empty()) return;
    Surface& out = panels_.loaded() ? panelScreen_ : screen_;
    int32_t width = 0, height = 0;
    for (const DialogPage& p : devPages_) {
        width = std::max(width, p.width);
        height = std::max(height, p.height);
    }
    const SheetLayout l = layOut(out, width, height);
    const auto write = [&](const std::string& text, const Rect& at, int alignX = -1) {
        if (text.empty() || at.width() <= 0) return;
        const Surface s = typesetNamed(text, "", at.width(), std::max(at.height(), 16), alignX, kSheetText);
        blit(out, at.left, at.top + (at.height() - s.height) / 2, s, s.bounds(), out.bounds());
    };
    fill(out, l.frame, argbColor(kSheetGround));
    fill(out, Rect{l.frame.left, l.frame.top, l.frame.right, l.frame.top + 20}, argbColor(kSheetBar));
    write(devTitle_, Rect{l.frame.left + 6, l.frame.top, l.frame.right - 6, l.frame.top + 20});
    for (size_t i = 0; i < devPages_.size(); ++i) {
        const int32_t tabWidth = l.tabs.width() / int32_t(devPages_.size());
        const Rect tab{l.tabs.left + int32_t(i) * tabWidth, l.tabs.top, l.tabs.left + int32_t(i + 1) * tabWidth - 2, l.tabs.bottom};
        fill(out, tab, argbColor(int(i) == devPage_ ? kSheetLit : kSheetBox));
        write(devPages_[i].title, tab, 0);
    }
    const DialogPage& page = devPages_[size_t(std::clamp(devPage_, 0, int(devPages_.size()) - 1))];
    DialogPage box;
    const DialogPage* shown = &page;
    if (devBox_ >= 0) {
        box.resource = 161;
        if (parseDialog(placedText("cheat-dialogs", "d161"), box)) shown = &box;
    }
    const CheatSheetForm form = cheatForm();
    for (const DialogControl& c : shown->controls) {
        if (!devVisible(c)) continue;
        const Rect at = l.place(c.at);
        std::string words = c.text;
        // (Words the original writes into its controls: the timer's and the trigger's group captions (games 11 to 16);
        // the items' and the flags' boxes "number - name" (games 4 to 11; items by the boot's INV names, the flags of
        // games 6 to 11 by the original's table of EV_ names); the names left empty otherwise.)
        if (page.resource == 136 && c.id == 1384 && isAnyOf(form, {CheatSheetForm::oneTargetPerTimer, CheatSheetForm::timerAlarms})) {
            words = Engine::fillForm(placedText("cheat-sheet", "timer_caption"), {uint32_t(devTimer_)}, {});
        } else if (page.resource == 136 && c.id == 1387 && form == CheatSheetForm::timerAlarms) {
            words = Engine::fillForm(placedText("cheat-sheet", "trigger_caption"), {uint32_t(devTrigger_), uint32_t(devTimer_)}, {});
        } else if (shown->resource == 135 && c.kind == kCheck && words.empty() && c.id >= 1001) {
            const int item = devItemOf(*shown, c.id);
            if (item >= 0 && size_t(item) < boot_.items.size()) {
                const std::string formText = placedText("cheat-sheet", "event_form");
                const std::string& name = boot_.items[size_t(item)].name;
                words = formText.empty() ? name : Engine::fillForm(formText, {uint32_t(item)}, {name});
            }
        } else if (shown->resource == 161 && c.kind == kCheck && words.empty() && c.id >= 1020 && c.id <= 1043) {
            const uint32_t flag = uint32_t(devBox_ * 24 + (c.id - 1020));
            words = Engine::fillForm(placedText("cheat-sheet", "event_form"), {flag}, {placedText("event-names", std::to_string(flag))});
        }
        switch (c.kind) {
            case kGroup:
                frameLines(out, Rect{at.left, at.top + 7, at.right, at.bottom}, kSheetLine);
                if (!words.empty()) {
                    const Rect caption{at.left + 6, at.top, std::min(at.right, at.left + 6 + int32_t(words.size()) * 8), at.top + 16};
                    fill(out, caption, argbColor(kSheetGround));
                    write(words, caption);
                }
                break;
            case kPush:
                fill(out, at, argbColor(kSheetBox));
                frameLines(out, at, kSheetLine);
                write(words, at, 0);
                break;
            case kCheck:
            case kRadio: {
                const int32_t side = std::min(at.height(), 12);
                const Rect mark{at.left, at.top + (at.height() - side) / 2, at.left + side, at.top + (at.height() - side) / 2 + side};
                fill(out, mark, argbColor(kSheetBox));
                frameLines(out, mark, kSheetLine);
                if (devChecked(*shown, c)) fill(out, Rect{mark.left + 3, mark.top + 3, mark.right - 3, mark.bottom - 3}, argbColor(kSheetText));
                write(words, Rect{mark.right + 4, at.top, at.right + 40, at.bottom});
                break;
            }
            case kEdit: {
                fill(out, at, argbColor(c.id == devFocus_ ? kSheetLit : kSheetBox));
                frameLines(out, at, kSheetLine);
                write(c.id == devFocus_ ? devTyped_ + "_" : devShown(*shown, c), Rect{at.left + 2, at.top, at.right + 24, at.bottom});
                break;
            }
            case kListBox: {
                fill(out, at, argbColor(kSheetBox));
                frameLines(out, at, kSheetLine);
                const std::vector<std::string> rows = devListLines(*shown, c.id);
                const int32_t lit = shown->resource == 135 && c.id == 1379 ? cheatBuffer_.hand + 1
                                    : shown->resource == 187 && c.id == 1443 ? devValuesFirst_
                                    : shown->resource == 187 && c.id == 1445 ? devFloatsFirst_ : -1;
                const auto top = devListTops_.find(c.id);
                const int32_t first = top != devListTops_.end() ? top->second : 0;
                for (int32_t r = first, n = 0; r < int32_t(rows.size()) && at.top + (n + 1) * 16 <= at.bottom; ++r, ++n) {
                    const Rect line{at.left + 2, at.top + n * 16, at.right - 14, at.top + (n + 1) * 16};
                    if (r == lit) fill(out, line, argbColor(kSheetLit));
                    write(rows[size_t(r)], line);
                }
                if (int32_t(rows.size()) * 16 > at.height()) {
                    fill(out, Rect{at.right - 12, at.top + 1, at.right - 1, at.bottom - 1}, argbColor(kSheetGround));
                    const int32_t total = int32_t(rows.size());
                    const int32_t from = at.top + int32_t(int64_t(at.height()) * first / total);
                    const int32_t to = at.top + int32_t(int64_t(at.height()) * std::min(total, first + at.height() / 16) / total);
                    fill(out, Rect{at.right - 9, from, at.right - 4, std::max(to, from + 2)}, argbColor(kSheetLine));
                }
                break;
            }
            case kCombo: {
                const Rect shut{at.left, at.top, at.right, std::min(at.bottom, at.top + 20)};
                fill(out, shut, argbColor(kSheetBox));
                frameLines(out, shut, kSheetLine);
                const std::vector<std::string> lines = devChoiceLines(c.id);
                const auto chosen = devChoices_.find(c.id);
                std::string line;
                if (chosen != devChoices_.end() && chosen->second >= 0 && size_t(chosen->second) < lines.size()) {
                    line = lines[size_t(chosen->second)];
                } else {
                    for (const std::string& each : lines) {
                        if (each != placedText("cheat-sheet", "false") && each != placedText("cheat-sheet", "true")) line = each;
                    }
                }
                write(line, Rect{shut.left + 3, shut.top, shut.right - 3, shut.bottom});
                break;
            }
            case kSpin: {
                const Rect down{at.left, at.top, (at.left + at.right) / 2 - 1, at.bottom};
                const Rect up{(at.left + at.right) / 2 + 1, at.top, at.right, at.bottom};
                fill(out, down, argbColor(kSheetBox));
                fill(out, up, argbColor(kSheetBox));
                frameLines(out, down, kSheetLine);
                frameLines(out, up, kSheetLine);
                break;
            }
            default:
                write(words, Rect{at.left, at.top, at.right + 40, std::max(at.bottom, at.top + 16)});
                break;
        }
    }
    // (The open drop-down list, over the controls under it.)
    for (const DialogControl& c : shown->controls) {
        if (c.id != devOpenChoice_ || c.kind != kCombo) continue;
        const Rect at = l.place(c.at);
        const int32_t below = std::min(at.bottom, at.top + 20);
        const std::vector<std::string> lines = devChoiceLines(c.id);
        const Rect list{at.left, below, at.right, below + int32_t(lines.size()) * 16};
        fill(out, list, argbColor(kSheetBox));
        frameLines(out, list, kSheetLine);
        for (size_t i = 0; i < lines.size(); ++i) write(lines[i], Rect{list.left + 3, list.top + int32_t(i) * 16, list.right - 3, list.top + int32_t(i + 1) * 16});
    }
    fill(out, l.ok, argbColor(kSheetBox));
    frameLines(out, l.ok, kSheetLine);
    write("OK", l.ok, 0);
    fill(out, l.cancel, argbColor(kSheetBox));
    frameLines(out, l.cancel, kSheetLine);
    write("Cancel", l.cancel, 0);
    if (!devMessage_.empty()) {
        fill(out, l.message, argbColor(kSheetBar));
        frameLines(out, l.message, kSheetLine);
        write(devMessage_, Rect{l.message.left + 10, l.message.top + 10, l.message.right - 10, l.message.top + 50}, 0);
        const Rect ok{(l.message.left + l.message.right) / 2 - 40, l.message.bottom - 34, (l.message.left + l.message.right) / 2 + 40, l.message.bottom - 10};
        fill(out, ok, argbColor(kSheetBox));
        frameLines(out, ok, kSheetLine);
        write("OK", ok, 0);
    }
}

}  // namespace krol::game
