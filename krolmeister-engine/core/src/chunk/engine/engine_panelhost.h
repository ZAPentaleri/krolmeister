// Part of the Krolmeister Project (2019-2026).
// What game 16's interface panels ask of the engine; shared by engine.cpp, which owns it, and engine_panels.cpp.
#pragma once

#include "engine_internal.h"
#include <tuple>
#include <initializer_list>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "../records/records.h"

namespace krol::game {

// What the panels ask of the engine (ndui::Host).
class Engine::PanelHost : public ndui::Host {
public:
    explicit PanelHost(Engine& e) : e_(e) {}

    std::shared_ptr<const Surface> panelPicture(const std::string& name) override {
        // (Games 16 to 18: the save and load boxes' picture is Engine_LoadSave's own; see askLoadSavePicture.)
        if (name == "Engine_LoadSave" && e_.has(Feature::panelInterface)) return e_.loadSavePicture_;
        try {
            if (!e_.resources_.standalone(name)) {
                if (std::shared_ptr<const Surface> own = e_.resources_.imageFrom(e_.panelArchive_, name)) return own;
            }
            if (!e_.resources_.has(name)) return nullptr;
            return e_.resources_.image(name);
        } catch (const Error& ex) {
            e_.log("interface picture " + name + " could not be read: " + ex.what());
            return nullptr;
        }
    }
    const Typefaces& panelFaces() const override { return e_.typefaces_; }
    bool panelColor(uint32_t number, size_t state, uint32_t& color) const override {
        const auto found = e_.panelColors_.find(number);
        if (found == e_.panelColors_.end()) return false;
        color = found->second[std::min<size_t>(state, 3)];
        return true;
    }
    bool panelFont(const std::string& name, std::string& kind, double& height) const override {
        const auto found = e_.panelFonts_.find(name);
        if (found == e_.panelFonts_.end()) return false;
        kind = found->second.kind;
        height = found->second.height;
        return true;
    }
    bool panelFontNumber(uint32_t number, std::string& kind, double& height) const override {
        const auto found = e_.numberedFonts_.find(number);
        if (found == e_.numberedFonts_.end()) return false;
        kind = found->second.kind;
        height = found->second.height;
        return true;
    }
    void log(const std::string& line) override { e_.log(line); }
    void panelPictureAsked(const std::string& name) override {
        if (name == "Engine_LoadSave" && e_.has(Feature::panelInterface)) e_.askLoadSavePicture();
    }
    // (Game 17: Engine_Autotext takes only 31, a text asked by its name; when the text tables hold
    // the name, the text is set on the sender, and otherwise nothing is answered.)
    bool panelTextAnswer(const ndui::Action& a, const std::string& sender, std::string& text) override {
        (void)sender;
        if (a.victim != "Engine_Autotext" || a.type != ndui::kAskString || !e_.hasText(a.text)) return false;
        text = e_.text(a.text);
        return true;
    }

    // (Games 16 and 17: the interface manager hands an action to the engine's handler of its
    // victim's name, and one the handler refuses gives the manager's warning with that name when DebugOutput is on; a
    // name with no handler at that time gives none. The kinds the handlers take. Both: the journal 1 and 12;
    // the task list 2 and 13; the index 9 and 12; the timer 12; the load and save boxes 1, 2, 12 and 13; the save
    // query 1, 2 and 9; the conversation 13 (its handler there while a conversation is up); the flags 8, 9, 10 and 30;
    // the pointer, its lit mark, the three volumes and the captions every kind. Game 16: the sound 1 to 3; the game's
    // window 2, 5, 6, 7, 13 and 30; the inventory 1, 2, 13, 101 and 102, and 12 only between a 101 and the next 102
    // (inventoryPicking_); the wolf commands 11 to 13 (while their record has its handler); the resources every kind.
    // Game 17: the sound 1, 2, 3 and 12; the game's window 2, 5 to 9, 13 and 30; the matte 13 and 30; the inventory
    // 1, 2, 3, 12 and 13, or, while the cheat menu is up, its page's 1, 2, 3 and 12; the cheat menu 1, 2, 5, 6, 13 and
    // 30; the scene box 12 and the stream box 1, 11 and 12, each taking every kind while the cheat menu is up; the
    // phone 12 and 13; the text tables' 31.)
    bool inventoryPicking_ = false;
    bool refusedAction(const ndui::Action& a) const {
        using Takes = std::map<std::string, std::vector<int32_t>>;
        static const Takes kBoth = {
            {"Engine_Journal", {1, 12}}, {"Engine_Tasklist", {2, 13}},      {"Engine_Index", {9, 12}},
            {"Engine_Timer", {12}},      {"Engine_Loader", {1, 2, 12, 13}}, {"Engine_Saver", {1, 2, 12, 13}},
            {"Engine_SaveQuery", {1, 2, 9}}, {"Engine_Flags", {8, 9, 10, 30}}};
        static const Takes kWithWolfCommands = {
            {"Engine_Sound", {1, 2, 3}}, {"Engine_GameWindow", {2, 5, 6, 7, 13, 30}},
            {"Engine_Inv", {1, 2, 13, 101, 102}}, {"Engine_WolfCommand", {11, 12, 13}}};
        static const Takes kWithCheatMenu = {
            {"Engine_Sound", {1, 2, 3, 12}}, {"Engine_GameWindow", {2, 5, 6, 7, 8, 9, 13, 30}}, {"Engine_Matte", {13, 30}},
            {"Engine_Inv", {1, 2, 3, 12, 13}}, {"Engine_Cheat", {1, 2, 5, 6, 13, 30}}, {"Engine_Scene", {12}},
            {"Engine_Stream", {1, 11, 12}}, {"Engine_CellPhone", {12, 13}}, {"Engine_Autotext", {31}}};
        const int32_t type = int32_t(a.type);
        const bool withWolfCommands = e_.has(Feature::refusedActionsByInventoryPick);
        if (a.victim == "Engine_Convo") {
            const bool talking = e_.textKind_ == TextKind::Conversation || !e_.choices_.empty();
            return talking && type != int32_t(ndui::kCommit);
        }
        if (withWolfCommands && a.victim == "Engine_WolfCommand" && !e_.panelHandlers_.count(a.victim)) return false;
        if (withWolfCommands && a.victim == "Engine_Inv" && type == int32_t(ndui::kSet)) return !inventoryPicking_;
        if (!withWolfCommands && e_.cheatOpen_) {
            if (a.victim == "Engine_Scene" || a.victim == "Engine_Stream") return false;
            if (a.victim == "Engine_Inv") return type < 1 || (type > 3 && type != int32_t(ndui::kSet));
        }
        for (const Takes* takes : {&kBoth, withWolfCommands ? &kWithWolfCommands : &kWithCheatMenu}) {
            const auto it = takes->find(a.victim);
            if (it != takes->end()) return std::find(it->second.begin(), it->second.end(), type) == it->second.end();
        }
        return false;
    }

    void panelAction(const ndui::Action& a, const std::string& sender) override {
        if (e_.has(Feature::inventoryPickByAction) && a.victim == "Engine_Inv" && (a.type == 101 || a.type == 102)) inventoryPicking_ = a.type == 101;
        if (e_.has(Feature::programWarnings) && e_.debugOutput() && refusedAction(a)) {
            e_.programWarning(e_.placedText("program-error", "invalid_action") +
                                  e_.fillForm(e_.placedText("program-error", "quoted"), {}, {a.victim}),
                              e_.placedText("program-error", "ui_manager_module"));
        }
        // (Games 17 and 18: while the cheat menu is up its inventory page takes the inventory's messages, as the
        // original's page stands in for the inventory's handler.)
        if (e_.hasCheatMenu() && (a.victim == "Engine_Cheat" || a.victim == "Engine_Scene" || a.victim == "Engine_Stream" ||
                                  (a.victim == "Engine_Inv" && e_.cheatOpen_))) {
            e_.cheatAction(a, sender);
            return;
        }
        // (Games 17 and 18: the inventory's own handler, see Engine::inventoryAction.)
        if (e_.has(Feature::inventoryHandler) && a.victim == "Engine_Inv") {
            e_.inventoryAction(a, sender);
            return;
        }
        if (a.victim == "Engine_Inv" && a.type == ndui::kCommit) {
            // An inventory button: its item taken in hand, or its close-up opened (Engine::takeItem).
            if (const ndui::Control* c = e_.panels_.control(sender)) {
                if (c->kind == ndui::Kind::InvButton) {
                    // (Game 16, with its interface library:
                    // the library's inventory button, clicked, fires its own actions, then tells Engine_Inv of its item
                    // (its number, its name, kind and scene, and for kind 4 its last number); for a kind-4 item the
                    // inventory then binds the button, by its name, to the value of that last number in the value
                    // table, sending nothing. The table's later re-sends hand the value to it
                    // (Engine::enterBoundValues).)
                    const int16_t item = c->invItem;
                    if (e_.has(Feature::boundItemValues) && c->invKind == 4 && c->invCount >= 0 && size_t(c->invCount) < kValueCount) {
                        e_.clickBinds_[c->name] = size_t(c->invCount);
                    }
                    e_.takeItem(item);
                }
            }
            return;
        }
        if (a.victim == "Engine_Convo" && a.type == ndui::kCommit) {
            // A reply chosen: its number is in its name (see Engine::syncPanels).
            const size_t hash = sender.rfind('#');
            if (hash != std::string::npos) e_.pickedChoice_ = std::atoi(sender.c_str() + hash + 1);
            else KROL_FALLBACK("chunk.panel.convo_no_index", sender);
            return;
        }
        // (Games 17 and 18: "disable" sent to the game's window pauses every stream and every sound
        // channel, and "enable" lets them go on; its ModalDialog does so as it shows and hides.)
        if (a.victim == "Engine_GameWindow" && e_.has(Feature::windowPause) && (a.type == ndui::kDisable || a.type == ndui::kEnable)) {
            e_.windowDisabled_ = a.type == ndui::kDisable;
            e_.mixer_.setPaused(e_.windowDisabled_ || e_.cheatOpen_ || e_.sheetOpen_);
            return;
        }
        // (Games 17 and 18: a value set on the game's window is the window mode to take
        // (the INI's WindowMode: 0 standard full screen, 1 windowed, 2 wide full screen), kept as asked; the client
        // keeps the window as it is, so windowed and full screen come from it (see windowMode).)
        if (a.victim == "Engine_GameWindow" && e_.has(Feature::windowModeSetting) && a.type == ndui::kCommit) {
            e_.chosenWindowMode_ = int32_t(a.value);
            return;
        }
        // (Games 16, 17 and 18: the game's window hidden with 0 quits the game at once;
        // with another value it runs the save query's routine (see saveQuery), which never quits by itself.)
        if (a.victim == "Engine_GameWindow" && a.type == ndui::kHide && e_.has(Feature::panelInterface)) {
            if (a.value == 0) {
                e_.log("the game's window is hidden: the program quits");
                e_.quitAsked_ = true;
            } else {
                saveQuery();
            }
            return;
        }
        // (Games 16, 17 and 18: the load box's and the save box's handlers. Engine_LoadSave is
        // the handler the boxes' pictures are asked of; each save keeps its picture (see Engine::takeSavePicture).)
        if (a.victim == "Engine_Loader" && e_.has(Feature::panelInterface)) {
            loadBox(a, sender);
            return;
        }
        if (a.victim == "Engine_Saver" && e_.has(Feature::panelInterface)) {
            saveBox(a, sender);
            return;
        }
        // (Games 16, 17 and 18: Engine_Cursor's set value (13), made a whole number, sets the
        // interface's pointer, -1 giving the scene's back, and puts the pointer's lit mark out; a value below -1 or
        // past the pointer table is refused, the pointer left as it was. The table is the kinds' and the items' entries
        // together. One value past the table's last entry is taken too
        // (and then reads past its table: leftover memory, a pointer's entry, so by DD-031
        // the handle sentinel, leftover.h's kHandle, which is refused, the pointer left as it was). Engine_CursorHot,
        // any action, lights the pointer while its value is not 0 (16, 17 and 18 alike).)
        if (a.victim == "Engine_Cursor" && e_.has(Feature::panelInterface)) {
            if (a.type == ndui::kCommit) {
                const int32_t to = int32_t(a.value);
                const int32_t kinds = int32_t(e_.boot_.pointerShapes.size() / 2);
                if (to >= -1 && to < kinds) {
                    e_.interfacePointer_ = to;
                    e_.interfacePointerLit_ = false;
                } else if (to == kinds) {
                    e_.log("Engine_Cursor set to " + std::to_string(to) + ", one past the pointer table: the program"
                           " would read leftover memory there, so it is refused");
                }
                // (Games 16 and 17: a value their test refuses gives the pointer setter's warning, its
                // words with the value and its module, when DebugOutput is on.)
                if (e_.has(Feature::programWarnings) && to != -1 && (to < 0 || to > kinds) && e_.debugOutput()) {
                    e_.programWarning(e_.fillFormList(e_.placedText("program-error", "ui_cursor_invalid"), {to}, {}),
                                      e_.placedText("program-error", "cursor_module"));
                }
            }
            return;
        }
        if (a.victim == "Engine_CursorHot" && e_.has(Feature::panelInterface)) {
            e_.interfacePointerLit_ = a.value != 0;
            return;
        }
        // (Games 16, 17 and 18: the save query's own control. Shown, it hides the save query
        // and shows the save box as Engine_Saver shown with 0 would; hidden, it hides the save query and hands back the
        // picture taken for the save; disabled (9), it hides the save query and drops the picture. Nothing in it quits:
        // what follows a "no" is the panel data's own next actions. The picture itself is not kept here (see
        // saveQuery).)
        if (a.victim == "Engine_SaveQuery" && e_.has(Feature::panelInterface)) {
            if (a.type == ndui::kShow) {
                e_.panelCommand(ndui::kHide, "SaveQueryDialog", "", 0);
                ndui::Action saver = a;
                saver.victim = "Engine_Saver";
                saver.value = 0;
                saveBox(saver, sender);
            } else if (a.type == ndui::kHide || a.type == ndui::kDisable) {
                e_.panelCommand(ndui::kHide, "SaveQueryDialog", "", 0);
            }
            return;
        }
        if (a.victim == "Engine_Saver" || a.victim == "Engine_Loader") {
            saveOrLoad(a, sender);
            return;
        }
        if (a.victim == "Engine_ClosedCaption" && a.type == ndui::kCommit) {
            if (const ndui::Control* c = e_.panels_.control(sender)) {
                Settings s = e_.settings_;
                s.closedCaptions = c->checked;
                e_.setSettings(s);
            }
            return;
        }
        if (a.victim == "Engine_Font" && e_.has(Feature::textSizeSetting)) {
            // (Game 18: Engine_Font takes 13 and 30 only; 13 sets the text size to a hundredth of
            // the number sent and gives the fonts marked to scale their new height (applyTextScale). Kept between
            // sittings as the INI's FontScale is.)
            if (a.type == ndui::kCommit) {
                Settings s = e_.settings_;
                s.fontScale = uint32_t(std::max(0.0, a.value * 10.0 + 0.5));
                e_.setSettings(s);
            }
            return;
        }
        if (a.type == ndui::kCommit && (a.victim == "Engine_VoiceVolume" || a.victim == "Engine_MusicVolume" || a.victim == "Engine_FXVolume")) {
            if (const ndui::Control* c = e_.panels_.control(sender)) {
                Settings s = e_.settings_;
                const size_t which = a.victim == "Engine_VoiceVolume" ? 0 : a.victim == "Engine_MusicVolume" ? 1 : 2;
                s.volume[which] = uint32_t(std::clamp(c->value, 0, 100));
                e_.setSettings(s);
            }
            return;
        }
        if (a.victim == "Engine_Journal") {
            // (As in the original: shown (1), the journal is made afresh and the page last chosen shown again; a
            // title chosen in its list (12) shows that page.)
            if (a.type == ndui::kShow) {
                e_.rebuildList(true);
                if (!e_.journalPage_.empty()) e_.panelCommand(ndui::kShow, e_.journalPage_, "", 0);
            } else if (a.type == ndui::kSet) {
                if (const ndui::Control* c = e_.panels_.control(sender)) e_.showJournalPage(c->selected);
            }
            return;
        }
        if (a.victim == "Engine_Tasklist") {
            // (As in the original: a task's box ticked or cleared (13); the list hidden (2) stops its sounds.)
            if (a.type == ndui::kCommit) {
                if (const ndui::Control* c = e_.panels_.control(sender)) e_.tickTask(sender, c->checked);
            } else if (a.type == ndui::kHide) {
                for (const BootData::PickedSound* s : {&e_.boot_.taskDoneSound, &e_.boot_.taskNotYetSound}) {
                    if (!s->names.empty()) e_.mixer().stop(s->channel);
                }
            }
            return;
        }
        if (a.victim == "Engine_Flags") {
            // (As in the original: 8 sets the flag the action names, 9 clears it, 10 turns it over.)
            const int16_t label = int16_t(a.value);
            if (a.type == ndui::kEnable) e_.setFlag(label, 1);
            else if (a.type == ndui::kDisable) e_.setFlag(label, 0);
            else if (a.type == 10) e_.setFlag(label, e_.flag(label, 1) ? 0 : 1);
            else KROL_FALLBACK("chunk.panel.flags_action", std::to_string(a.type) + " from " + sender);
            return;
        }
        if (a.victim == "Engine_CellPhone") {
            // (As in the original: a line clicked commits to the phone, which finds the entry whose line it is, by
            // the line's name and the text it shows, shuts the phone's dialog and runs the entry's scene on the
            // call's own stream, unless a call is under way. A line showing its number is no entry's.)
            // (A commit sent by a record carries its text, the words its key gives (see PanelCommand), matched the
            // same way: "PB:" and what the line shows.)
            if (a.type != ndui::kCommit) {
                KROL_FALLBACK("chunk.panel.cellphone_action", std::to_string(a.type) + " from " + sender);
                return;
            }
            const std::string asked = sender.empty() ? a.text : sender;
            if (sender.empty()) e_.log("phone line asked by a record: " + asked);
            for (const PhoneBookLine& entry : e_.phoneBook()) {
                const std::string shown = entry.flag != 0xFFFF && !e_.flag(int16_t(entry.flag), 1) ? entry.number : entry.contact;
                if (asked != "PB:" + shown) continue;
                e_.panelCommand(ndui::kDisable, "CellPhoneDialog", "", 0);
                if (!e_.parallelStream("CellPhoneStream")) {
                    e_.beginStream("CellPhoneStream", entry.scene, 0);
                }
                return;
            }
            KROL_FALLBACK("chunk.panel.cellphone_no_line", asked);
            return;
        }
        if (a.victim == "Engine_Sound") {
            // (As in the original: 3 mutes the channel the action names, or lets it be heard again. Game 16:
            // 2 pauses a channel that is playing, keeping its place, and 1 resumes a paused one.)
            const int channel = int(a.value);
            if (a.type == ndui::kToggle) {
                e_.mixer().setMuted(channel, !e_.mixer().muted(channel));
            } else if (a.type == ndui::kHide && e_.has(Feature::channelPanelsPause)) {
                if (e_.mixer().playing(channel) && !e_.mixer().channelPaused(channel)) e_.mixer().setChannelPaused(channel, true);
            } else if (a.type == ndui::kShow && e_.has(Feature::channelPanelsPause)) {
                if (e_.mixer().channelPaused(channel)) e_.mixer().setChannelPaused(channel, false);
            } else if (a.type == ndui::kHide) {
                e_.mixer().stop(channel);
            }
            else e_.log("interface action " + std::to_string(a.type) + " to Engine_Sound is not done yet");
            return;
        }
        const auto handler = e_.panelHandlers_.find(a.victim);
        if (handler != e_.panelHandlers_.end()) {
            const Engine::PanelHandler copy = handler->second;  // (it may change the handlers)
            copy(a, sender);
            return;
        }
        e_.log("interface action " + std::to_string(a.type) + " to " + a.victim + " from " + sender + " is not done yet");
    }

    std::string panelText(const ndui::Action& a, const std::string& sender) override {
        if (a.victim == "Engine_Index") {
            // A game value by its number, as the interface library writes a number: in the library's own form, with
            // the control's two numbers for the width and the places (as in the original). The form is read from the
            // package; a package that does not place it shows nothing.
            const ndui::Control* c = e_.panels_.control(sender);
            return fillValueForm(e_.placedText("panel-values", "value_form"),
                                 {c ? int(c->var[0]) : 0, c ? int(c->var[1]) : 0}, double(e_.value(size_t(a.value))));
        }
        if (a.victim == "Engine_ClosedCaption") {
            // (With the game's marks in it, which the panels read. While the conversation box is up, what is said
            // there is written in it, not here.)
            if (e_.textKind_ == TextKind::Conversation && !e_.choices_.empty()) return "";
            return e_.settings_.closedCaptions ? e_.caption_ : std::string();
        }
        if (a.victim == "Engine_Timer") {
            // (Games 16, 17 and 18: the game writes the clock itself, from the player's
            // minutes: hours (the minutes' hours modulo 12, 0 shown as 12), two-figure minutes and the original's own
            // lower-case mark of the day, the afternoon's from the twelfth hour on with no wrap at 24, in the
            // original's own form; games 17's and 18's twenty-four-hour setting (the INI's ClockFormat 24) writes the
            // hours and minutes in its other form. The forms and marks are the original's text, read from the package;
            // a package that does not place them shows nothing. The twenty-four-hour setting is set by hand in each
            // client's own settings store, as the original's INI switch is: see Engine::setClockFormat24.)
            const uint32_t minutes = e_.playerMinutes();
            const uint32_t hours = minutes / 60;
            if (e_.has(Feature::clock24Setting) && e_.settings_.clockFormat24) {
                return Engine::fillForm(e_.placedText("clock", "twenty_four_hour"), {hours, minutes % 60}, {});
            }
            return Engine::fillForm(e_.placedText("clock", "twelve_hour"), {hours % 12 == 0 ? 12u : hours % 12, minutes % 60},
                                    {e_.placedText("clock", hours >= 12 ? "pm" : "am")});
        }
        return "";
    }

    double panelNumber(const ndui::Action& a, const std::string& sender) override {
        (void)sender;
        if (a.victim == "Engine_VoiceVolume") return e_.settings_.volume[0];
        if (a.victim == "Engine_MusicVolume") return e_.settings_.volume[1];
        if (a.victim == "Engine_FXVolume") return e_.settings_.volume[2];
        if (a.victim == "Engine_ClosedCaption") return e_.settings_.closedCaptions ? 1 : 0;
        // (Game 18: asked (30), Engine_Font answers 1 when the text size is within a hundredth
        // of a hundredth of the number sent, else 0: whether that button's size is the one chosen.)
        if (a.victim == "Engine_Font" && e_.has(Feature::textSizeSetting)) {
            return std::fabs(double(e_.settings_.fontScale) / 1000.0 - a.value / 100.0) < 0.01 ? 1 : 0;
        }
        // (Games 17 and 18: asked, the game's window answers 1 when the number sent is its
        // window mode (the INI's WindowMode), else 0: whether that VidMode button is the one chosen. Krolmeister's
        // window gives it: windowed 1, full screen 0, or 2 once the player has chosen the wide one.)
        if (a.victim == "Engine_GameWindow" && e_.has(Feature::windowModeSetting)) return e_.windowMode() == int32_t(a.value) ? 1 : 0;
        if (a.victim == "Engine_Flags") return e_.flag(int16_t(a.value), 1) ? 1 : 0;
        if (a.victim == "Engine_Timer" && a.value >= 0) {
            // A meter on a timer (the cold and the warmth): what is left of the time to the timer's first time to act
            // at, a hundred at the start; -1 while the timer is not going or has no such time (as in the original).
            const Timer& t = e_.timer(size_t(a.value));
            const uint32_t total = !t.alarms.empty() ? t.alarms.front().atMs : t.targetMs;
            if (t.state == Timer::kOff || total == 0) return -1;
            return double(int32_t(100.0 - double(t.elapsedMs) / double(total) * 100.0));
        }
        return 0;
    }

private:
    // (Games 16, 17 and 18: the routine run by the game's window hidden with a value, and in
    // game 17 by its load box shown with 0: a picture of the game is taken for a save; then, when a game is under way
    // and the save's "saved" mark does not hold, the save query shows; otherwise the picture is dropped and nothing
    // more is done; the save query's buttons are worked by Engine_SaveQuery. (The picture: Engine::takeSavePicture.)
    void saveQuery() {
        e_.takeSavePicture();
        if (e_.gameUnderWay_ && e_.unsaved_) e_.panelCommand(ndui::kShow, "SaveQueryDialog", "", 0);
        else e_.savePicture_.reset();
    }

    // (Game 17's load box: shown with a value, its list is filled with the saved games, the
    // load button enabled when there are any and disabled when not, the first chosen (LoadList's 13 with 0), and the
    // box shown; shown with 0, the save query's routine (see saveQuery); a name set is the one chosen, and unless empty
    // the saved game's date and time are written into LoadGameDetails (see Engine::savedWhen); a value set loads the
    // game the chosen name names, then the chosen name becomes the save box's last saved one and is forgotten, the box
    // hidden and LoadList emptied (its 6); a value set while the chosen name is "_StartNewGame_" starts the new game
    // first, then does the same; hidden, the name is forgotten and the box hidden. With a name chosen, LoadScreenshot
    // is also sent 14 naming Engine_LoadSave, which hands it the chosen game's picture (Engine::askLoadSavePicture).)
    // (Games 16 and 18: the same routine. Game 16's differs in two places: a value set to
    // "_StartNewGame_" starts the new game and does nothing more; after a load LoadList's text is set to "" (its
    // library's set-text action, which empties a list).)
    void loadBox(const ndui::Action& a, const std::string& sender) {
        if (a.type == ndui::kShow && a.value == 0) {
            saveQuery();
            return;
        }
        if (a.type == ndui::kShow) {
            const std::vector<std::string> names = e_.savedNames();
            if (ndui::Control* l = e_.panels_.control("LoadList")) {
                l->items = names;
                l->selected.clear();
            }
            e_.loadChoice_ = names.empty() ? std::string() : names.front();
            e_.panelCommand(names.empty() ? ndui::kDisable : ndui::kEnable, "LoadButton", "", 0);
            e_.panelCommand(ndui::kCommit, "LoadList", "", 0);
            e_.panelCommand(ndui::kShow, "LoadDialog", "", 0);
            return;
        }
        if (a.type == ndui::kSet) {
            if (!a.text.empty()) {
                e_.loadChoice_ = a.text;
            } else if (const ndui::Control* l = e_.panels_.control(sender); l && l->kind == ndui::Kind::ListBox) {
                e_.loadChoice_ = l->selected;
            }
            if (!e_.loadChoice_.empty()) {
                const std::string when = e_.savedWhen(e_.loadChoice_);
                if (!when.empty()) e_.panelCommand(ndui::kSet, "LoadGameDetails", when, 0);
                e_.panelCommand(ndui::kPicture, "LoadScreenshot", "Engine_LoadSave", 0);
            }
            return;
        }
        if (a.type == ndui::kCommit) {
            const std::string name = e_.loadChoice_;
            if (name.empty()) return;
            if (name == "_StartNewGame_") {
                e_.startNewGame();
                if (e_.has(Feature::loadListResetOnCommit)) return;
            } else {
                e_.saveName_ = name;
                e_.loadNamed();
            }
            // (Games 17 and 18, after a load or a new game alike: the chosen name becomes the save box's last saved one
            // and is forgotten.)
            if (!e_.has(Feature::loadListResetOnCommit)) {
                e_.lastSaved_ = name;
                e_.loadChoice_.clear();
            }
            e_.panelCommand(ndui::kHide, "LoadDialog", "", 0);
            if (e_.has(Feature::loadListResetOnCommit)) e_.panelCommand(ndui::kSet, "LoadList", "", 0);
            else e_.panelCommand(ndui::kClearList, "LoadList", "", 0);
            return;
        }
        if (a.type == ndui::kHide) {
            e_.loadChoice_.clear();
            e_.panelCommand(ndui::kHide, "LoadDialog", "", 0);
        }
    }

    // (Games 16, 17 and 18: the save box keeps two names, the one last saved under and the one
    // being typed. Shown, its list is filled with the saved games as the load box's is, the typed name becomes the last
    // saved one and SaveName is given it, and the box shown; hidden, the box is hidden, SaveList emptied (17, 18: its
    // 6; 16: its set text, which empties a list there) and the typed name forgotten. A name set (typed, or chosen in
    // the list) is refused when empty, holding any of < > : * ? " / \ |, or equal to "_StartNewGame_" (the load box's
    // new game), SaveName then given the typed name back; otherwise it becomes the typed name. A value set with a typed
    // name hides the box, empties SaveList, saves the game under the name, which becomes the last saved one, and
    // forgets the typed name.) (17's and 18's refusal of a name whose saved game's path, in the player's documents
    // folder under the game's own folder, would pass 259 characters is computed from that folder, not a value known
    // only at run time; Krolmeister keeps its saves in its own store, whose own limit (Engine::saveNameKept) is refused
    // here the same way, with a notice; the original's rule is not applied, being looser than Krolmeister's for any
    // documents folder of 97 characters or fewer.) (The picture: shown, after the box, a
    // picture of the game is taken for the save (Engine::takeSavePicture) and SaveScreenshot sent 14 naming
    // Engine_LoadSave, which hands it that picture; hidden, the picture is dropped; a save keeps the picture held. The
    // original's box hides itself and empties its list by messages it posts, taken after the save; so here the save
    // comes first.)
    void saveBox(const ndui::Action& a, const std::string& sender) {
        const auto emptyList = [&]() {
            if (e_.has(Feature::loadListResetOnCommit)) e_.panelCommand(ndui::kSet, "SaveList", "", 0);
            else e_.panelCommand(ndui::kClearList, "SaveList", "", 0);
        };
        if (a.type == ndui::kShow) {
            if (ndui::Control* l = e_.panels_.control("SaveList")) {
                l->items = e_.savedNames();
                l->selected.clear();
            }
            e_.typedSave_ = e_.lastSaved_;
            e_.panelCommand(ndui::kSet, "SaveName", e_.typedSave_, 1);
            e_.panelCommand(ndui::kShow, "SaveDialog", "", 0);
            e_.takeSavePicture();
            e_.panelCommand(ndui::kPicture, "SaveScreenshot", "Engine_LoadSave", 0);
            return;
        }
        if (a.type == ndui::kHide) {
            e_.panelCommand(ndui::kHide, "SaveDialog", "", 0);
            emptyList();
            e_.typedSave_.clear();
            e_.savePicture_.reset();
            return;
        }
        if (a.type == ndui::kSet) {
            std::string name = a.text;
            if (name.empty()) {
                if (const ndui::Control* c = e_.panels_.control(sender)) name = c->kind == ndui::Kind::ListBox ? c->selected : c->text;
            }
            if (name.empty() || name.find_first_of("<>:*?\"/\\|") != std::string::npos || name == "_StartNewGame_" ||
                !e_.saveNameKept(name)) {
                e_.panelCommand(ndui::kSet, "SaveName", e_.typedSave_, 0);
                return;
            }
            e_.typedSave_ = name;
            return;
        }
        if (a.type != ndui::kCommit || e_.typedSave_.empty()) return;
        const std::string typed = e_.typedSave_;
        e_.saveName_ = typed;
        e_.saveNamed();
        e_.lastSaved_ = typed;
        e_.typedSave_.clear();
        e_.panelCommand(ndui::kHide, "SaveDialog", "", 0);
        emptyList();
    }

    // The save and load boxes, over the engine's saved games by name. (Reached by no title: the panels are game 16
    // to 18's, whose boxes are worked, above.)
    void saveOrLoad(const ndui::Action& a, const std::string& sender) {
        const bool saver = a.victim == "Engine_Saver";
        const std::string box = saver ? "SaveDialog" : "LoadDialog";
        const std::string list = saver ? "SaveList" : "LoadList";
        if (a.type == ndui::kShow) {
            if (ndui::Control* l = e_.panels_.control(list)) {
                l->items = e_.savedNames();
                l->selected.clear();
            }
            if (saver) e_.panels_.setText("SaveName", "");
            e_.loadChoice_.clear();
            ndui::Action to = a;
            to.victim = box;
            e_.panels_.act(to, sender);
            return;
        }
        if (a.type == ndui::kHide) {
            ndui::Action to = a;
            to.victim = box;
            e_.panels_.act(to, sender);
            return;
        }
        if (a.type == ndui::kSet) {
            // A choice: a saved game picked in the list, or the new game's button ("_StartNewGame_").
            if (!a.text.empty()) {
                e_.loadChoice_ = a.text;
            } else if (const ndui::Control* l = e_.panels_.control(sender); l && l->kind == ndui::Kind::ListBox) {
                e_.loadChoice_ = l->selected;
            }
            return;
        }
        if (a.type != ndui::kCommit) return;
        if (saver) {
            const ndui::Control* name = e_.panels_.control("SaveName");
            std::string chosen = name ? name->text : std::string();
            if (chosen.empty()) return;
            e_.saveName_ = chosen;
            e_.saveNamed();
            e_.panels_.act({ndui::kOnUse, ndui::kHide, box, false, 0, ""}, sender);
            return;
        }
        if (e_.loadChoice_ == "_StartNewGame_") {
            e_.panels_.act({ndui::kOnUse, ndui::kHide, box, false, 0, ""}, sender);
            e_.startNewGame();
            return;
        }
        if (e_.loadChoice_.empty()) return;
        e_.saveName_ = e_.loadChoice_;
        e_.panels_.act({ndui::kOnUse, ndui::kHide, box, false, 0, ""}, sender);
        e_.loadNamed();
    }

    Engine& e_;
};

}  // namespace krol::game
