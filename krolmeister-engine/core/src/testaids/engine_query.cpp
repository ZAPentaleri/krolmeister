// Part of the Krolmeister Project (2019-2026).

#include "../chunk/engine/engine_internal.h"

#include <cctype>

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../chunk/records/records.h"
#include "point_names.h"

#ifdef KROL_ENGINE_QUERY

namespace krol::game {

// ── test and query aids ──────────────────────────────────────────────────

// Test points are found in the game's own picture; where the panels are drawn over a larger screen (game 16), they
// are given at the panels' size, as the pointer is (rounded up, so that the pointer's scaling down finds them again).
bool Engine::toPointerSpace(bool found, int32_t& x, int32_t& y) const {
    if (!found || !panels_.loaded() || screen_.width <= 0 || screen_.height <= 0) return found;
    x = (x * kPanelWidth + screen_.width - 1) / screen_.width;
    y = (y * kPanelHeight + screen_.height - 1) / screen_.height;
    return true;
}

bool Engine::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    return toPointerSpace(testPointInGame(name, x, y), x, y);
}

bool Engine::testHotspot(bool over, int32_t& x, int32_t& y) const {
    return toPointerSpace(testHotspotInGame(over, x, y), x, y);
}

// The menu's buttons by name, in the order of MenuButton.
const char* const kMenuNames[] = {"credits", "new", "load", "continue", "second-chance", "setup", "exit", "help", "more"};

// Places on a screen for tests: "menu:new", "menu:continue", "menu:help", "menu:exit" and the rest
// of the menu's buttons by name, and "help:done".
bool Engine::screenPoint(const std::string& name, int32_t& x, int32_t& y) const {
    auto middle = [&](const Rect& r) { return detail::middlePoint(r, x, y); };
    if (name == "help:done") return screen_now_ == Screen::Help && middle(boot_.help.done);
    if (name.rfind("loadsave:", 0) == 0) {
        // "loadsave:save", "loadsave:load", "loadsave:cancel", and "loadsave:first" (the newest saved game's row).
        if (screen_now_ != Screen::LoadSave) return false;
        const std::string what = name.substr(9);
        if (what == "save") return middle(boot_.loadSave.button[0].place);
        if (what == "load") return middle(boot_.loadSave.button[3].place);
        if (what == "cancel") return middle(boot_.loadSave.button[4].place);
        if (what == "first") return middle(boot_.loadSave.row[savePage_ == 0 ? 1 : 0]);
        if (what == "name") return middle(boot_.loadSave.nameRow);
        return false;
    }
    if (name.rfind("query:", 0) == 0) {
        // "query:yes", "query:no", "query:cancel": the buttons of the question on screen.
        if (screen_now_ != Screen::Query) return false;
        const std::string what = name.substr(6);
        const int b = what == "yes" ? 0 : what == "no" ? 1 : what == "cancel" ? 2 : -1;
        return b >= 0 && middle(boot_.query[queryDialog(queryFor_)].place[size_t(b)]);
    }
    if (name.rfind("setup:", 0) == 0) {
        // "setup:done", "setup:captions", "setup:automove", and for a slider ("setup:voice",
        // "setup:music", "setup:effects") the place that sets it to half.
        if (screen_now_ != Screen::Setup) return false;
        const std::string what = name.substr(6);
        if (what == "done") return middle(boot_.setup.done);
        if (what == "captions") return middle(boot_.setup.box[0]);
        if (what == "automove") return middle(boot_.setup.box[1]);
        const int k = what == "voice" ? 0 : what == "music" ? 1 : what == "effects" ? 2 : -1;
        if (k < 0) return false;
        const Rect& track = boot_.setup.track[size_t(k)];
        const auto& run = boot_.setup.run[size_t(k)];
        const int32_t travel = std::max(run.right - run.left, 1);
        y = (track.top + track.bottom) / 2;
        for (x = track.left; x < track.right; ++x) {
            if ((x - run.left) * 100 / travel == 50) return true;
        }
        return false;
    }
    if (name == "bar:phone") {
        for (const BarButton& b : boot_.buttons) {
            if (b.id == kPhoneButton) return screen_now_ == Screen::Game && middle(b.area);
        }
        return false;
    }
    if (name.rfind("phone:", 0) == 0) return screen_now_ == Screen::Phone && phone_.testPoint(name, x, y);
    if (name == "bar:notebook") {
        for (const BarButton& b : boot_.buttons) {
            if (b.id == kNotebookButton) return screen_now_ == Screen::Game && middle(b.area);
        }
        return false;
    }
    if (name.rfind("notebook:", 0) == 0) {
        // "notebook:close", "notebook:journal", "notebook:tasks" (the tabs), and "notebook:task":
        // the first task in view that is not yet ticked.
        if (screen_now_ != Screen::Notebook) return false;
        const std::string what = name.substr(9);
        if (what == "close") return middle(boot_.notebook.close.place);
        if (what == "journal") return middle(boot_.notebook.tab[0].place);
        if (what == "tasks") return middle(boot_.notebook.tab[1].place);
        // "notebook:task:KEY" is the task whose text has that key.
        const std::string wanted = what.rfind("task:", 0) == 0 ? what.substr(5) : "";
        if ((what != "task" && wanted.empty()) || notebookTab_ != 1) return false;
        const auto found = lists_.find(3);
        if (found == lists_.end()) return false;
        for (const NotebookLine& line : notebookLines_) {
            const ListEntry& entry = found->second[line.entry];
            const int32_t top = boot_.notebook.window.top + line.top - notebookScroll_;
            if (!wanted.empty() && entry.key != wanted) continue;
            if (entry.mark == 0 || tickedTasks_.count(entry.key) || top < boot_.notebook.window.top ||
                top + 4 >= boot_.notebook.window.bottom) continue;
            x = boot_.notebook.window.left + boot_.notebook.window.width() / 2;
            y = top + 4;
            return true;
        }
        return false;
    }
    if (name == "bar:menu" || name == "bar:help") {
        for (const BarButton& b : boot_.buttons) {
            if (b.id == (name == "bar:menu" ? kMenuBarButton : boot_.helpButton)) return screen_now_ == Screen::Game && middle(b.area);
        }
        return false;
    }
    if (name.rfind("menu:", 0) != 0 || screen_now_ != Screen::Menu) return false;
    for (size_t b = 0; b < boot_.menu.place.size(); ++b) {
        if (name.substr(5) == kMenuNames[b]) return middle(boot_.menu.place[b]);
    }
    return false;
}

// The middle of the first live hotspot that is away from the turning edges, or (over = false) a point of the view
// that is over none and away from those edges.
bool Engine::testHotspotInGame(bool over, int32_t& x, int32_t& y) const {
    const int32_t edge = boot_.horizontalEdge;
    auto live = [](const Record& r) { return r.active && !r.done && r.hasHotspot; };
    if (over) {
        for (const auto& r : records_) {
            const int32_t cx = (r->hotspot.left + r->hotspot.right) / 2, cy = (r->hotspot.top + r->hotspot.bottom) / 2;
            if (!live(*r) || cx < edge || cx >= boot_.viewport.width() - edge) continue;
            x = cx + boot_.viewport.left;
            y = cy + boot_.viewport.top - sceneScroll();
            return true;
        }
        return false;
    }
    for (int32_t vy = 8; vy < boot_.viewport.height(); vy += 16) {
        for (int32_t vx = edge + 8; vx < boot_.viewport.width() - edge; vx += 16) {
            bool clear = true;
            for (const auto& r : records_) clear = clear && !(live(*r) && r->hotspot.contains(vx, vy + sceneScroll()));
            if (!clear) continue;
            x = vx + boot_.viewport.left;
            y = vy + boot_.viewport.top;
            return true;
        }
    }
    return false;
}

bool Engine::testPointInGame(const std::string& name, int32_t& x, int32_t& y) const {
    if (screenPoint(name, x, y)) return true;
    for (const auto& r : records_) {
        if (!r->active || r->done || !r->testPoint(name, x, y)) continue;
        x += boot_.viewport.left;
        y += boot_.viewport.top - sceneScroll();
        return true;
    }
    // (A puzzle that does not name its way out itself: "exit", "exit:SCENE" and "exitflag:FLAG" are the middle of
    // the area that leaves it, which every puzzle gives the pointer. Such a puzzle has one way out.)
    if (name == "exit" || name.rfind("exit:", 0) == 0 || name.rfind("exitflag:", 0) == 0) {
        for (const auto& r : records_) {
            if (!r->active || r->done) continue;
            const Rect leave = r->exitArea();
            if (leave.empty()) continue;
            x = boot_.viewport.left + (leave.left + leave.right) / 2;
            y = boot_.viewport.top - sceneScroll() + (leave.top + leave.bottom) / 2;
            return true;
        }
    }
    return false;
}

std::string Engine::testText(const std::string& name) const {
    // The player's set-up choices: "setting:voice", "setting:music", "setting:effects" (0 to 100),
    // "setting:captions" and "setting:automove" (on or off).
    // "notebook:journal", "notebook:tasks": how many entries each list has (once the notebook
    // has been opened); "notebook:ticked": how many tasks the player has ticked.
    // "phone:typed": the digits on the phone's screen; "phone:contacts": how many are in its directory.
    // "saves": how many saved games there are; "savename": the name on the Load & Save screen.
    // "timer:N": a timer's state, as the original numbers them (0 off, 1 counting, 2 held, 5
    // and 6 waiting for its time).
    if (name.rfind("timer:", 0) == 0) return std::to_string(timers_[size_t(std::atoi(name.c_str() + 6)) % timers_.size()].state);
    // "panels": the interface panels shown (game 16), in the order they are drawn; "panel:NAME": a control's place
    // and whether it shows.
    if (name == "panels" || name == "panels:all") {
        std::string out;
        for (const ndui::Panel& p : const_cast<ndui::Panels&>(panels_).all()) {
            if (p.visible() || name == "panels:all") out += (out.empty() ? "" : " ") + p.name();
        }
        return out;
    }
    // "panelparts:NAME": a panel's controls, each as "NAME:PICTURE:L,T,R,B" (its picture and the part of it shown).
    if (name.rfind("panelparts:", 0) == 0) {
        std::string out;
        for (const ndui::Panel& p : const_cast<ndui::Panels&>(panels_).all()) {
            if (p.name() != name.substr(11)) continue;
            for (const ndui::Control& c : p.children) {
                const Rect& r = c.element.source;
                out += (out.empty() ? "" : " ") + c.name + ":" + (c.element.texture.empty() ? "-" : c.element.texture) + ":" +
                       std::to_string(r.left) + "," + std::to_string(r.top) + "," + std::to_string(r.right) + "," + std::to_string(r.bottom);
            }
        }
        return out.empty() ? "none" : out;
    }
    if (name.rfind("panel:", 0) == 0) {
        const ndui::Control* c = const_cast<ndui::Panels&>(panels_).control(name.substr(6));
        if (!c) return "none";
        return std::string(c->visible ? "shown " : "hidden ") + std::to_string(c->at.left) + "," + std::to_string(c->at.top) + "," +
               std::to_string(c->at.right) + "," + std::to_string(c->at.bottom);
    }
    // "frame": which background frame of the scene shows (which way a turning view faces).
    if (name == "frame") return std::to_string(current_.frame);
    // "bars": each character's bar (one where there is one character), "|" between characters: each button as
    // "ID:PICTURE:L,T,R,B", its resting look. "panelart:NAME" (game 16): a panel control's picture and its part.
    if (name == "bars") {
        const auto rect = [](const Rect& r) {
            return std::to_string(r.left) + "," + std::to_string(r.top) + "," + std::to_string(r.right) + "," + std::to_string(r.bottom);
        };
        std::string out;
        const std::vector<std::vector<BarButton>> all = bars_.empty() ? std::vector<std::vector<BarButton>>{boot_.buttons} : bars_;
        for (size_t c = 0; c < all.size(); ++c) {
            if (c) out += " | ";
            for (size_t i = 0; i < all[c].size(); ++i) {
                out += (i ? " " : "") + std::to_string(all[c][i].id) + ":" + all[c][i].image + ":" + rect(all[c][i].look[0]);
            }
        }
        return out;
    }
    if (name.rfind("panelart:", 0) == 0) {
        const ndui::Control* c = const_cast<ndui::Panels&>(panels_).control(name.substr(9));
        if (!c) return "none";
        const Rect& r = c->element.source;
        return c->element.texture + ":" + std::to_string(r.left) + "," + std::to_string(r.top) + "," + std::to_string(r.right) + "," +
               std::to_string(r.bottom);
    }
    // "resources": each thing the player has an amount of, as written out, with its picture and that picture's part
    // ("12.50@ART:L,T,R,B").
    if (name == "resources") {
        std::string out;
        for (size_t i = 0; i < boot_.resources.size(); ++i) {
            const Rect& part = boot_.resources[i].source;
            out += (i ? " " : "") + amountText(resource(i), boot_.resources[i].decimals) + "@" + boot_.resources[i].image + ":" +
                   std::to_string(part.left) + "," + std::to_string(part.top) + "," + std::to_string(part.right) + "," + std::to_string(part.bottom);
        }
        return out;
    }
    // "effect": what a fade is doing.
    if (name == "effect") {
        static const char* const phases[] = {"none", "waiting", "fading", "holding"};
        return phases[effect_.phase];
    }
    if (name == "saves") return std::to_string(savedNames().size());
    if (name == "savename") return saveName_;
    if (name == "phone:typed") return phone_.typed();
    // "phone:mode": what the phone is showing; "phone:links", "phone:mail": how many of each it has.
    if (name == "phone:mode") return phone_.modeName();
    if (name == "phone:links") return std::to_string(phone_.links().size());
    if (name == "phone:mail") return std::to_string(phone_.mail().size());
    if (name == "phone:contacts") return std::to_string(phone_.contacts().size());
    if (name == "notebook:ticked") return std::to_string(tickedTasks_.size());
    if (name == "notebook:journal" || name == "notebook:tasks") {
        const auto found = lists_.find(name == "notebook:tasks" ? 3 : 4);
        return std::to_string(found == lists_.end() ? 0 : found->second.size());
    }
    // "typing": the characters the place being typed into takes, or nothing.
    if (name == "typing") return typingChars();
    // "captioned": "yes" while a caption is up, else "no".
    if (name == "captioned") return caption_.empty() ? "no" : "yes";
    // "pointer:drawn": "yes" if the pointer as it now is draws something that can be seen, else "no".
    if (name == "pointer:drawn") {
        const bool item = pointerItem_ != -1 && size_t(pointerItem_) < boot_.items.size();
        if (boot_.pointerKinds == 0) return "no";
        const size_t slot = pointerSlot();
        const std::shared_ptr<const Surface>& picture = item ? itemPointerPicture_ : pointerPicture_;
        if (slot >= boot_.pointerShapes.size() || boot_.pointerShapes[slot].source.empty() || !picture) return "no";
        // (Drawn onto two plain grounds of different colors: where it shows, one of them changes.)
        const Rect& source = boot_.pointerShapes[slot].source;
        for (const uint32_t ground : {rgb(1, 2, 3), rgb(250, 251, 252)}) {
            Surface s(source.width(), source.height());
            fill(s, s.bounds(), ground);
            blit(s, 0, 0, *picture, source, s.bounds());
            for (uint32_t p : s.pixels) {
                if (p != ground) return "yes";
            }
        }
        return "no";
    }
    // "bar:N": whether bar icon N is "on" or "off" in the scene showing.
    if (name.rfind("bar:", 0) == 0) return barIconOff(uint32_t(std::atoi(name.c_str() + 4))) ? "off" : "on";
    if (name.rfind("setting:", 0) == 0) {
        const std::string what = name.substr(8);
        if (what == "voice") return std::to_string(settings_.volume[0]);
        if (what == "music") return std::to_string(settings_.volume[1]);
        if (what == "effects") return std::to_string(settings_.volume[2]);
        if (what == "captions") return settings_.closedCaptions ? "on" : "off";
        if (what == "automove") return settings_.autoMove ? "on" : "off";
        return "";
    }
    for (const auto& r : records_) {
        if (!r->active || r->done) continue;
        const std::string text = r->testText(name);
        if (!text.empty()) return text;
    }
    return "";
}

std::vector<std::string> Engine::describeHotspots() const {
    std::vector<std::string> out;
    out.push_back("scene " + std::to_string(current_.scene) + " frame " + std::to_string(current_.frame) + " of " +
                  std::to_string(background_ ? background_->frameCount() : 0) + " \"" + sceneDescription_ + "\"");
    for (const BarButton& b : boot_.buttons) {
        out.push_back("bar button " + std::to_string(b.id) + " at " + std::to_string(b.area.left) + "," + std::to_string(b.area.top) +
                      " to " + std::to_string(b.area.right) + "," + std::to_string(b.area.bottom));
    }
    std::string have = "inventory:";
    for (int16_t item : itemOrder_) have += " " + (size_t(item) < boot_.items.size() ? boot_.items[size_t(item)].name : std::to_string(item));
    out.push_back(have + (heldItem_ != -1 ? " | in hand: " + std::to_string(heldItem_) : ""));
    if (inventoryOpen_) {
        const size_t shown = inventoryShown().size();
        for (size_t n = 0; n < shown && n < boot_.inventorySlots.size(); ++n) {
            const Rect& s = boot_.inventorySlots[n];
            out.push_back("inventory slot " + std::to_string(n) + " at " + std::to_string(s.left) + "," + std::to_string(s.top));
        }
    }
    for (const auto& r : records_) {
        if (!r->active || r->done || !r->hasHotspot) continue;
        const Rect h = r->hotspot.moved(boot_.viewport.left, boot_.viewport.top - sceneScroll());
        out.push_back(std::to_string(h.left) + "," + std::to_string(h.top) + " to " + std::to_string(h.right) + "," +
                      std::to_string(h.bottom) + "  type " + std::to_string(r->type) + "  " + r->description);
    }
    return out;
}

namespace {

bool amountsInConditions = false;  // set while a game with things to spend is described
bool valueTestsInConditions = false;  // set while a game whose kind 13 tests a value is described
bool flagsFromOne = false;  // set while a game whose flags hold 1 clear and 2 set is described
bool orBothMarked = false;  // set while a game that joins two conditions by "or" only when both carry the mark is described

// A flag's value as the description gives it: 1 set, 0 clear, whatever the game's own values for those are.
int32_t describedFlagValue(int32_t value) { return flagsFromOne ? (value >= 2 ? 1 : 0) : value; }

// The same for every "fN=V" of a written condition ("f44=2&i3=1" becomes "f44=1&i3=1" where flags hold 1 and 2).
std::string describedFlagValues(const std::string& text) {
    if (!flagsFromOne) return text;
    const auto digit = [&](size_t at) { return at < text.size() && std::isdigit(static_cast<unsigned char>(text[at])) != 0; };
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
        const bool atomStart = i == 0 || std::strchr("&|([", text[i - 1]) != nullptr;
        if (atomStart && text[i] == 'f') {
            size_t j = i + 1;
            if (j < text.size() && text[j] == '-') ++j;
            const size_t number = j;
            while (digit(j)) ++j;
            if (j > number && j < text.size() && text[j] == '=' && digit(j + 1)) {
                size_t k = j + 1;
                while (digit(k)) ++k;
                out += text.substr(i, j + 1 - i) + std::to_string(describedFlagValue(std::atoi(text.c_str() + j + 1)));
                i = k;
                continue;
            }
        }
        out += text[i++];
    }
    return out;
}

std::string conditionsText(const Dependency& d, bool outermost) {
    if (d.children.empty() && !outermost) {
        std::string leaf = std::to_string(d.type) + ":" + std::to_string(d.label) + ":" + std::to_string(d.type == 2 ? describedFlagValue(d.condition) : d.condition);
        if (d.type == 6) {
            leaf += ":" + std::to_string(d.hours) + ":" + std::to_string(d.minutes) + ":" + std::to_string(d.seconds) + ":" + std::to_string(d.milliseconds);
        }
        if (d.type == 9) leaf += ":" + std::to_string(d.hours) + ":" + std::to_string(d.minutes) + ":" + std::to_string(d.milliseconds);
        // (A test of a value of the table, in the games whose summary makes kind 13 one: whether it is against another
        // value (1) or a number, and that value or number.)
        if (d.type == 13 && valueTestsInConditions) leaf += ":" + std::to_string(d.hours == 1 ? 1 : 0) + ":" + std::to_string(d.milliseconds);
        // (In a game with things to spend, this kind compares an amount: the amount is its last number.)
        if (d.type == 10 && amountsInConditions) leaf += ":" + std::to_string(d.milliseconds);
        return leaf;
    }
    std::string out;
    for (size_t i = 0; i < d.children.size(); ++i) {
        out += conditionsText(d.children[i], false);
        if (i + 1 < d.children.size()) out += d.children[i].orNext && (!orBothMarked || d.children[i + 1].orNext) ? "|" : "&";
    }
    return outermost ? out : "(" + out + ")";
}

}  // namespace

std::vector<std::string> Engine::describeRawRecords(uint16_t scene) {
    std::vector<std::string> out;
    std::vector<Chunk> chunks;
    try {
        // (A scene known by name, as game 17's films are, under its name.)
        const auto named = namedScenes_.find(scene);
        chunks = resources_.chunksWithIncludes(named != namedScenes_.end() ? named->second : "S" + std::to_string(scene));
    } catch (const Error& ex) {
        out.push_back(std::string("scene could not be read: ") + ex.what());
        return out;
    }
    static const char* hex = "0123456789abcdef";
    uint16_t index = 0;
    for (const Chunk& chunk : chunks) {
        if (chunk.tag != "ACT") continue;
        In in(chunk.data);
        const std::string description = in.name(0x30);
        const uint8_t type = in.u8();
        in.u8();  // (how it runs)
        const std::string mechanic = mechanicName(type);
        std::string bytes;
        for (size_t i = 0x32; i < chunk.data.size(); ++i) {
            bytes += hex[chunk.data[i] >> 4];
            bytes += hex[chunk.data[i] & 15];
        }
        out.push_back(std::to_string(index) + " " + std::to_string(type) + " " + (mechanic.empty() ? "?" : mechanic) + " " +
                      std::to_string(chunk.data.size() - 0x32) + " \"" + description + "\" " + bytes);
        ++index;
    }
    return out;
}

std::vector<std::string> Engine::describeGame() {
    // (Reading a record may draw from the game's dice, as one that picks from a list does: they are put back as
    // they were, so that describing the game changes nothing of how it then plays.)
    struct KeepDice {
        std::mt19937& dice;
        const std::mt19937 kept;
        ~KeepDice() { dice = kept; }
    } keepDice{random_, random_};
    std::vector<std::string> out;
    amountsInConditions = hasResources();
    valueTestsInConditions = boot_.valueConditions;
    flagsFromOne = flagClearValue() == 1;
    orBothMarked = has(Feature::conditionsHeldOnceMet) && !has(Feature::orMarkJoinsNext);
    // What becomes of each item once it is used on something (see ItemInfo::keep).
    for (size_t i = 0; i < boot_.items.size(); ++i) {
        out.push_back("item " + std::to_string(i) + " after-use " + std::to_string(boot_.items[i].keep) + " scene " +
                      std::to_string(boot_.items[i].scene));
    }
    // What the camera counts as photographed: the scene, the flag that says so, and the flag set besides.
    for (const BootData::Camera::Subject& s : boot_.camera.subjects) {
        out.push_back("camera-subject " + std::to_string(s.scene) + " f" + std::to_string(s.taken) + " f" + std::to_string(s.label) + "=" + std::to_string(s.value));
    }
    // The phone's directory: where a call to each number leads, and the number before it (10: listed).
    for (const Phone::Contact& c : phone_.contacts()) {
        // (With a short key of the number's digits, so that entries of one number are told without the number shown.)
        uint32_t key = 2166136261u;
        for (uint8_t d : c.digits) key = (key ^ d) * 16777619u;
        out.push_back("phone-number " + c.name + " s" + std::to_string(c.scene) + " tag " + std::to_string(c.tag) + " key " + std::to_string(key % 100000u));
    }
    // The original's reply routines decide by the state of the game, in code. What they can offer at all is
    // found by running them on many made-up states; under which conditions is not worked out.
    struct MadeUp : ProgramState {
        std::mt19937 dice{12345};
        std::map<uint32_t, uint32_t> flags;
        std::map<uint32_t, bool> items;
        uint32_t level = 0;
        uint32_t clear = 0;  // (a flag's clear value: set is one more)
        uint32_t flagValue(uint32_t index) override {
            const auto found = flags.find(index);
            if (found != flags.end()) return found->second;
            return flags[index] = clear + krol::UniformInt<uint32_t>(0, 1)(dice);
        }
        bool itemHeld(uint32_t index) override {
            const auto found = items.find(index);
            if (found != items.end()) return found->second;
            return items[index] = krol::UniformInt<int>(0, 1)(dice) != 0;
        }
        uint32_t difficulty() override { return level; }
        std::mt19937& random() override { return dice; }
        void log(const std::string& line) override { (void)line; }
    };
    // For each scene a routine can lead to: what every made-up state it was offered in had in common, among
    // the flags and items the routine looked at. That is what the reply needs (when it needs one thing or
    // another, neither shows).
    using Looked = std::set<std::tuple<char, uint32_t, uint32_t>>;
    std::map<std::pair<char, int32_t>, std::map<uint16_t, Looked>> offered;
    const auto programScenes = [&](char what, int32_t character) -> const std::map<uint16_t, Looked>& {
        const auto key = std::make_pair(what, character);
        const auto found = offered.find(key);
        if (found != offered.end()) return found->second;
        std::map<uint16_t, Looked>& scenes = offered[key];
        if (!programLogic_) return scenes;
        MadeUp state;
        state.clear = flagClearValue();
        for (int turn = 0; turn < 3000; ++turn) {
            state.flags.clear();
            state.items.clear();
            state.level = uint32_t(turn % 2);
            std::vector<uint16_t> led;
            if (what == 'p') {
                for (const ProgramReply& r : programLogic_->replies(state, size_t(character))) led.push_back(r.scene);
            } else if (const std::optional<ProgramReply> bye = programLogic_->goodbye(state, size_t(character))) {
                led.push_back(bye->scene);
            }
            Looked looked;
            for (const auto& [index, value] : state.flags) looked.insert({'f', index, value});
            for (const auto& [index, held] : state.items) looked.insert({'i', index, held ? 1u : 0u});
            for (uint16_t scene : led) {
                const auto before = scenes.find(scene);
                if (before == scenes.end()) {
                    scenes[scene] = looked;
                    continue;
                }
                Looked both;
                for (const auto& one : before->second) {
                    if (looked.count(one) != 0) both.insert(one);
                }
                before->second = std::move(both);
            }
        }
        return scenes;
    };
    // Where the game keeps a character's replies and goodbyes as records of a scene of the character's own:
    // each scene such a record can lead to, with the record's own conditions.
    // (game 16 names the file of the records itself: it comes as the fact's "when".)
    std::map<std::pair<char, std::string>, std::vector<std::pair<uint16_t, std::string>>> kept;
    const auto dataScenes = [&](char what, int32_t character, const std::string& file) -> const std::vector<std::pair<uint16_t, std::string>>& {
        std::string from = file;
        if (from.empty()) {
            const std::vector<uint16_t>& scenes = what == 'p' ? boot_.replyScenes : boot_.goodbyeScenes;
            if (character >= 0 && size_t(character) < scenes.size() && scenes[size_t(character)] != kNoScene) {
                from = "S" + std::to_string(scenes[size_t(character)]);
            }
        }
        const auto key = std::make_pair(what, from);
        const auto found = kept.find(key);
        if (found != kept.end()) return found->second;
        std::vector<std::pair<uint16_t, std::string>>& list = kept[key];
        if (from.empty() || !resources_.has(from)) return list;
        try {
            for (const Chunk& chunk : parseChunks(resources_.data(from))) {
                if (chunk.tag != "ACT") continue;
                const std::unique_ptr<Record> record = loadRecord(chunk.data, *this);
                std::string sound;
                std::vector<uint16_t> to;
                if (!record || !record->reply(sound, to)) continue;
                for (uint16_t scene : to) list.emplace_back(scene, conditionsText(record->dependencies, true));
            }
        } catch (const Error&) {
        }
        return list;
    };
    // (Games 17 and 18: track which scenes are begin-stream targets and which have explicit end-stream records,
    // so that auto-end stream scenes can be given a synthetic back-fact for the planner.)
    std::set<uint16_t> streamSceneTargets, scenesWithEndStream;
    std::vector<std::string> mapCalls;  // (game 1: the records that open the map)
    for (const std::string& name : resources_.names()) {
        if (name.size() < 2 || name[0] != 's' || name.find_first_not_of("0123456789", 1) != std::string::npos) continue;
        std::vector<Chunk> chunks;
        try {
            chunks = resources_.chunksWithIncludes(name);
        } catch (const Error&) {
            continue;
        }
        int index = 0;
        for (const Chunk& chunk : chunks) {
            if (chunk.tag != "ACT") continue;
            std::string line = name.substr(1) + " " + std::to_string(index++);
            std::string place;  // (where the record is clicked, and whether it waits for nothing: see below)
            try {
                const std::unique_ptr<Record> record = loadRecord(chunk.data, *this);
                if (!record) {
                    out.push_back(line + " ? | | unread");
                    continue;
                }
                line += " " + std::to_string(record->type) + (record->hasHotspot ? "h" : "") + " | " + conditionsText(record->dependencies, true) + " |";
                // (Its place, for the planner: a place wholly under an earlier one of the same scene that waits for
                // nothing is never clicked, as the first place found under the pointer takes the click.)
                std::vector<Place> spots;
                record->places(spots);
                for (const Place& spot : spots) {
                    const Rect& h = spot.area;
                    if (h.empty()) continue;
                    place += std::string(place.empty() ? "" : "\n") + "hotspot " + line.substr(0, line.find(' ', line.find(' ') + 1)) + " " + std::to_string(spot.frame) + " " +
                             std::to_string(h.left) + " " + std::to_string(h.top) + " " + std::to_string(h.right) + " " + std::to_string(h.bottom) + " " +
                             (conditionsText(record->dependencies, true).empty() ? "1" : "0");
                }
                std::vector<Fact> facts;
                record->facts(facts);
                if (mechanicName(record->type).rfind("map-call:", 0) == 0) mapCalls.push_back("map-call " + name.substr(1) + " " + std::to_string(index - 1));
                // (Games 17 and 18: track begin-stream targets and scenes with explicit end-stream for auto-end
                // back-facts.)
                if (has(Feature::streamsSideBySide)) {
                    const std::string& mech = mechanicName(record->type);
                    if (mech == "begin-stream") {
                        for (const Fact& f : facts)
                            if (f.what == 's' && f.value == 1) streamSceneTargets.insert(uint16_t(f.number));
                    } else if (mech == "end-stream") {
                        scenesWithEndStream.insert(uint16_t(std::atoi(name.c_str() + 1)));
                    }
                }
                // (Game 17: what the scenes the record runs by name on a stream beside the main one set, flags and
                // items given, is told as the record's own, whatever those scenes' records wait for: a film's flag set
                // as it ends, a script's. Scenes they run by name in turn are followed, a few deep.)
                if (has(Feature::streamsSideBySide)) {
                    std::vector<std::pair<std::string, std::string>> todo = record->namedScenes();
                    std::set<std::string> seen;
                    for (size_t at = 0; at < todo.size() && at < 64; ++at) {
                        const std::string named = todo[at].first, under = todo[at].second;
                        if (!seen.insert(lowerAscii(named) + "|" + under).second || !resources_.has(named)) continue;
                        try {
                            for (const Chunk& inner : resources_.chunksWithIncludes(named)) {
                                if (inner.tag != "ACT") continue;
                                const std::unique_ptr<Record> sub = loadRecord(inner.data, *this);
                                if (!sub) continue;
                                std::vector<Fact> more;
                                sub->facts(more);
                                for (const Fact& f : more) {
                                    // (Not a flag of the scene: the named scene's own, gone with it.)
                                    const bool own = f.what == 'f' && f.number >= 1000 + sceneFlagFirst() && f.number < 1000 + sceneFlagFirst() + sceneFlagCount();
                                    if ((f.what == 'f' || f.what == 'i' || f.what == 's') && f.value != 0 && !own) {
                                        const std::string combined = f.when.empty() ? under : (under.empty() ? f.when : under + "&" + f.when);
                                        const bool told = std::any_of(facts.begin(), facts.end(), [&](const Fact& g) {
                                            return g.what == f.what && g.number == f.number && g.value == f.value && g.when == combined;
                                        });
                                        if (!told) facts.push_back({f.what, f.number, f.value, combined});
                                    }
                                }
                                // (A scene run in turn under what this one is run under, unless it has
                                // a condition of its own.)
                                for (const auto& [next, when] : sub->namedScenes()) todo.emplace_back(next, when.empty() ? under : when);
                            }
                        } catch (const std::exception&) {
                        }
                    }
                }
                // (From game 17, scene 32767 is no change of scene, as changeScene takes it: not a fact.)
                if (has(Feature::noSceneIs32767)) {
                    facts.erase(std::remove_if(facts.begin(), facts.end(), [](const Fact& f) { return f.what == 's' && f.number == 0x7FFF; }),
                                facts.end());
                }
                for (const Fact& f : facts) {
                    if (f.what == 'p' || f.what == 'g') {
                        for (const auto& [to, common] : programScenes(f.what, f.number)) {
                            std::string when = "program";
                            for (const auto& [kind, index, value] : common) {
                                when += std::string("&") + kind + std::to_string(index) + "=" + std::to_string(kind == 'f' ? describedFlagValue(int32_t(value)) : int32_t(value));
                            }
                            line += " s" + std::to_string(to) + "=1[" + when + "]";
                        }
                        for (const auto& [to, when] : dataScenes(f.what, f.number, f.when)) {
                            line += " s" + std::to_string(to) + "=1" + (when.empty() ? "" : "[" + when + "]");
                        }
                        continue;
                    }
                    if (f.what == 'c') {
                        // (An item's close-up looked at: its scene, for an item only looked at that has one.)
                        const size_t item = size_t(f.number);
                        if (f.number >= 0 && item < boot_.items.size() && boot_.items[item].keep == 3 && boot_.items[item].scene != kNoScene &&
                            !(has(Feature::closeUpSceneZeroRefused) && boot_.items[item].scene == 0)) {
                            line += " s" + std::to_string(boot_.items[item].scene) + "=1";
                            // (Where the item looked at is taken out of the inventory while its close-up is up, the
                            // one kept as viewed goes back into it as the close-up is left: had from then on.)
                            if ((has(Feature::lookedItemTakenOut) || has(Feature::viewedItemAddedOnReturn)) && f.value == 1) line += " i" + std::to_string(f.number) + "=1";
                        }
                        continue;
                    }
                    line += std::string(" ") + f.what + std::to_string(f.number) + "=" + std::to_string(f.what == 'f' ? describedFlagValue(f.value) : f.value);
                    if (!f.when.empty()) line += "[" + describedFlagValues(f.when) + "]";
                }
            } catch (const std::exception& ex) {
                line += std::string(" ? | | error: ") + ex.what();
            }
            out.push_back(line);
            for (size_t from = 0; from < place.size();) {
                const size_t to = std::min(place.find('\n', from), place.size());
                out.push_back(place.substr(from, to - from));
                from = to + 1;
            }
        }
    }
    // (Games 17 and 18: a side-stream scene that lacks an explicit end-stream auto-ends when its records are idle.
    // A synthetic back-fact lets the planner exit such scenes.)
    if (has(Feature::streamsSideBySide)) {
        for (uint16_t target : streamSceneTargets) {
            if (!scenesWithEndStream.count(target))
                out.push_back(std::to_string(target) + " 9999 27 | | b0=1");
        }
    }
    // (Game 1: its map screen, from the boot's MAP chunk: the eight scenes its places lead to, by day and by night, are
    // those whose frame button opens it.)
    if (has(Feature::mapScenesFromChunk) && !has(Feature::mapFixedScenes) && boot_.mapChunk.size() >= 494) {
        const auto word = [&](size_t at) { return uint16_t(boot_.mapChunk[at] | (boot_.mapChunk[at + 1] << 8)); };
        std::set<uint16_t> buttons;
        for (int night = 0; night < 2; ++night) {
            const std::array<uint16_t, 4> access = mapAccessAtOpening(night != 0);
            for (size_t place = 0; place < 4; ++place) {
                const uint16_t to = word(446 + 6 * (place + 4 * size_t(night)));
                buttons.insert(to);
                if (access[place] != 0) out.push_back("map-way " + std::to_string(place) + (night ? " night " : " day ") + std::to_string(to));
            }
        }
        for (uint16_t scene : buttons) out.push_back("map-button " + std::to_string(scene));
        out.push_back("map-night " + std::to_string(kMapNightFlags[0]) + " " + std::to_string(kMapNightFlags[1]));
        out.insert(out.end(), mapCalls.begin(), mapCalls.end());
    }
    // (Game V01: its map screen, from the boot's MAP chunk: the seven places open now lead to their day scene from 7:00
    // to 18:00 by the clock and to their night scene at every other hour; its frame button opens it in the scenes of
    // mapButtonLive. "map-clock FROM TO": the day's minutes.)
    if (has(Feature::mapFixedScenes) && boot_.mapChunk.size() >= kMapWithLooksSize) {
        const auto word = [&](size_t at) { return uint16_t(boot_.mapChunk[at] | (boot_.mapChunk[at + 1] << 8)); };
        for (size_t place = 0; place < 7; ++place) {
            if (mapAccess_[place] != 1) continue;
            out.push_back("map-way " + std::to_string(place) + " day " + std::to_string(word(906 + 8 * place)));
            out.push_back("map-way " + std::to_string(place) + " night " + std::to_string(word(962 + 8 * place)));
        }
        for (uint16_t scene : {0, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 125, 219, 220}) out.push_back("map-button " + std::to_string(scene));
        out.push_back("map-clock 420 1080");
        out.insert(out.end(), mapCalls.begin(), mapCalls.end());
    }
    if (const char* path = std::getenv("KROL_DESCRIBE_DUMP")) {
        std::ofstream f(path);
        for (const std::string& line : out) f << line << "\n";
    }
    return out;
}

std::vector<std::string> Engine::describePlaces() {
    std::vector<std::string> out;
    out.push_back("view " + std::to_string(boot_.viewport.width()) + " " + std::to_string(boot_.viewport.height()));
    for (const std::string& name : resources_.names()) {
        if (name.size() < 2 || name[0] != 's' || name.find_first_not_of("0123456789", 1) != std::string::npos) continue;
        std::vector<Chunk> chunks;
        try {
            chunks = resources_.chunksWithIncludes(name);
        } catch (const Error&) {
            continue;
        }
        int index = -1;
        for (const Chunk& chunk : chunks) {
            if (chunk.tag != "ACT") continue;
            ++index;
            try {
                const std::unique_ptr<Record> record = loadRecord(chunk.data, *this);
                if (!record) continue;
                std::vector<Place> places;
                record->places(places);
                // (Whether touching it leads to a scene that holds a conversation: for sorting people from things.)
                std::vector<Fact> facts;
                record->facts(facts);
                bool talks = false;
                for (const Fact& f : facts) talks = talks || (f.what == 's' && f.number >= 0 && f.number < 0xFFFF && sceneTalks(uint16_t(f.number)));
                for (const Place& p : places) {
                    out.push_back(name.substr(1) + " " + std::to_string(index) + " " + std::to_string(record->type) + " " +
                                  std::to_string(p.frame) + " " + std::to_string(p.area.left) + " " + std::to_string(p.area.top) + " " +
                                  std::to_string(p.area.right) + " " + std::to_string(p.area.bottom) + " " + std::to_string(p.cursor) + (talks ? " talks" : "") +
                                  (record->character().empty() ? "" : " character " + record->character()));
                }
            } catch (const std::exception&) {
                continue;
            }
        }
    }
    takeLog();
    return out;
}

std::vector<std::string> Engine::describeWaiting() const {
    std::vector<std::string> out;
    for (const auto& r : records_) {
        if (r->active || r->done) continue;
        std::vector<const Dependency*> open{&r->dependencies};
        while (!open.empty()) {
            const Dependency* d = open.back();
            open.pop_back();
            for (const Dependency& child : d->children) open.push_back(&child);
            if (d->satisfied || !d->children.empty()) continue;
            std::string need;
            if (d->type == 2) need = "flag " + std::to_string(d->label) + " = " + std::to_string(d->condition);
            else if (d->type == 1) need = "item " + std::to_string(d->label) + " = " + std::to_string(d->condition);
            else if (d->type == 11) need = "item " + std::to_string(d->label) + " in hand";
            else if (d->type != 0 && d->type != 18 && d->type != 19) need = "condition of kind " + std::to_string(d->type);
            if (!need.empty()) out.push_back(need + "  (for: type " + std::to_string(r->type) + " " + r->description + ")");
        }
    }
    return out;
}

bool Engine::recordTestPoint(uint16_t scene, uint16_t index, const std::string& name, int32_t& x, int32_t& y) const {
    for (const auto& r : records_) {
        if (r->fromScene != scene || r->fromIndex != index || !r->active || r->done) continue;
        if (!r->testPoint(name, x, y)) return false;
        x += boot_.viewport.left;
        y += boot_.viewport.top - sceneScroll();
        return true;
    }
    return false;
}

bool Engine::mapPoint(int place, int32_t& x, int32_t& y) const {
    // (Game V01: the frame's button, or one of its seven places in the view.)
    if (has(Feature::mapFixedScenes)) {
        if (boot_.mapChunk.size() < kMapWithLooksSize || place < -1 || place > 6) return false;
        const Rect r = place < 0 ? boot_.mapButton : mapRect(760 + 16 * size_t(place));
        x = (r.left + r.right) / 2 + (place < 0 ? 0 : boot_.viewport.left);
        y = (r.top + r.bottom) / 2 + (place < 0 ? 0 : boot_.viewport.top);
        // (The button takes a click only while the whole pointer picture lies inside it: the plain pointer's picture
        // is centered in it, its hot point where that puts it.)
        const size_t slot = size_t(pointerArrow()) * 2;
        if (place < 0 && has(Feature::mapButtonByPicture) && slot < boot_.pointerShapes.size()) {
            const auto& shape = boot_.pointerShapes[slot];
            x = (r.left + r.right - (shape.source.width() - 1)) / 2 + shape.hotX;
            y = (r.top + r.bottom - (shape.source.height() - 1)) / 2 + shape.hotY;
        }
        return true;
    }
    if (!has(Feature::mapScenesFromChunk) || has(Feature::mapFixedScenes) || boot_.mapChunk.size() < 494 || place < -1 || place > 3) return false;
    // (The button is on the screen; the places are in the view.)
    const Rect r = place < 0 ? mapButtonRect() : mapRect(354 + 16 * size_t(place));
    x = (r.left + r.right) / 2 + (place < 0 ? 0 : boot_.viewport.left);
    y = (r.top + r.bottom) / 2 + (place < 0 ? 0 : boot_.viewport.top);
    return true;
}

bool Engine::recordPlace(uint16_t scene, uint16_t index, Rect& out) const {
    for (const auto& r : records_) {
        if (r->fromScene != scene || r->fromIndex != index || !r->active || r->done || !r->hasHotspot) continue;
        out = r->hotspot.moved(boot_.viewport.left, boot_.viewport.top - sceneScroll());
        return true;
    }
    return false;
}

int Engine::recordTakingClick(int32_t x, int32_t y) const {
    for (const auto& r : records_) {
        if (!r->active || r->done || !r->hasHotspot) continue;
        if (r->hotspot.moved(boot_.viewport.left, boot_.viewport.top - sceneScroll()).contains(x, y)) return int(r->fromIndex);
    }
    return -1;
}

uint32_t Engine::talker() const {
    for (const auto& r : records_) {
        if (r.get() == talking_) return (uint32_t(r->fromScene) << 16) | r->fromIndex;
    }
    return kNoRecord;
}

std::vector<uint16_t> Engine::choiceScenes() const {
    return talking_ && !choices_.empty() ? talking_->choiceScenes() : std::vector<uint16_t>();
}

std::vector<Rect> Engine::hotspotAreas() const {
    std::vector<Rect> out;
    for (const auto& r : records_) {
        if (!r->active || r->done || !r->hasHotspot) continue;
        out.push_back(r->hotspot.moved(boot_.viewport.left, boot_.viewport.top - sceneScroll()));
    }
    return out;
}

bool Engine::testSolve() {
    for (const std::unique_ptr<Record>& r : records_) {
        if (r->active && !r->done && r->testSolve(*this)) {
            log("test: puzzle ended as solved (" + r->description + ")");
            return true;
        }
    }
    return false;
}

int Engine::puzzleRecord() const {
    for (const std::unique_ptr<Record>& r : records_) {
        if (r->active && !r->done && puzzles_.count(mechanics_[r->type]) != 0) return int(r->fromIndex);
    }
    return -1;
}

uint64_t Engine::stateNumber() const {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    mix(current_.scene);
    mix(current_.frame);
    for (uint8_t f : flags_) mix(f);
    for (bool have : items_) mix(have ? 1 : 0);
    mix(uint64_t(uint16_t(heldItem_)));
    return h;
}

std::vector<uint16_t> Engine::flagsSet() const {
    std::vector<uint16_t> out;
    for (size_t i = 0; i < flags_.size(); ++i) {
        // (the numbers below 1000 unchanged)
        if (flags_[i] > flagClearValue()) out.push_back(uint16_t(i >= ownFlagCount() ? i - ownFlagCount() : i));
    }
    return out;
}

std::vector<int16_t> Engine::wantedInHand() const {
    std::vector<int16_t> out;
    for (const auto& r : records_) {
        if (r->active || r->done) continue;
        std::vector<const Dependency*> open{&r->dependencies};
        while (!open.empty()) {
            const Dependency* d = open.back();
            open.pop_back();
            for (const Dependency& child : d->children) open.push_back(&child);
            if (d->type == 11 && !d->satisfied && d->children.empty()) out.push_back(d->label);
        }
    }
    return out;
}

uint32_t Engine::flagsSetCount() const {
    uint32_t n = 0;
    for (uint8_t f : flags_) n += f > flagClearValue() ? 1 : 0;
    return n;
}

}  // namespace krol::game

#endif  // KROL_ENGINE_QUERY
