// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"

namespace krol::game {

// ── player state ────────────────────────────────────────────────────────

// Where a flag is kept. A number from 1000 on is kept from the start of the store. Numbers below 1000 are kept apart,
// after the game's own (see lowFlagsApart): games 17 and 18 as their originals (whose own flags are a table read at
// the whole number, and whose scene's flags 1010 on are the scene's own); games 3 to 16 as theirs, which index the flag
// table from the number, so that a lower one is a word of memory before the table, set by no other flag (the data's:
// games 3, 5 and 10 to 15 clear 512, which nothing else in the games names; game 9 asks 30 and game 15 asks 8 at 0,
// which nothing sets); games 1 and 2 number all their flags below 1000, from 0, so where they are kept is all one. A
// saved game keeps them with the rest, and one saved before has them as never set. (No later game runs on this engine.)
int32_t Engine::flagIndex(int32_t label) const {
    if (label >= 1000) return label - 1000;
    if (lowFlagsApart() && label >= 0 && size_t(label) < kLowFlagCount) return int32_t(ownFlagCount()) + label;
    return label;
}

// The game's own flags in the store, before those numbered below 1000.
size_t Engine::ownFlagCount() const {
    const size_t low = lowFlagsApart() ? kLowFlagCount : 0;
    return flags_.size() >= low ? flags_.size() - low : 0;
}

// ── the puzzle table (game 6's TABL and table-index records) ──
//
// Game 6: the boot's TABL chunk is the table as it
// starts, 0x4fd3 bytes: +0 the count N (also the highest value), +2 a base sound name (33), +0x21 the current values
// (a word per index), +0x49 the right values, +0x73 a source rect per value (value 1 first), +0x1b3 a caption of 1000
// bytes per value. The live table lies in the block a saved game keeps; here its current values are kept among the
// kept texts (so in the saved game), taken from the boot's copy until one is changed.

namespace {
int32_t tableWord(const Bytes& t, size_t at) { return at + 2 <= t.size() ? int32_t(t[at] | (t[at + 1] << 8)) : 0; }
int32_t tableLong(const Bytes& t, size_t at) {
    return at + 4 <= t.size() ? int32_t(uint32_t(t[at]) | uint32_t(t[at + 1]) << 8 | uint32_t(t[at + 2]) << 16 | uint32_t(t[at + 3]) << 24) : 0;
}
std::string tableText(const Bytes& t, size_t at, size_t most) {
    std::string s;
    for (size_t i = at; i < t.size() && i < at + most && t[i] != 0; ++i) s.push_back(char(t[i]));
    return s;
}
}  // namespace

int32_t Engine::puzzleTableCount() const { return hasPuzzleTable() ? tableWord(boot_.puzzleTable, 0) : 0; }

int32_t Engine::puzzleTableValue(int32_t index) const {
    if (!hasPuzzleTable() || index < 0 || index >= 20) return 0;
    const std::string kept = keptTextOf("table values");
    if (kept.empty()) return tableWord(boot_.puzzleTable, 0x21 + size_t(index) * 2);
    std::istringstream in(kept);
    int32_t v = 0;
    for (int32_t i = 0; i <= index; ++i) in >> v;
    return v;
}

void Engine::setPuzzleTableValue(int32_t index, int32_t value) {
    if (!hasPuzzleTable() || index < 0 || index >= 20) {
        KROL_FALLBACK("chunk.state.puzzle_table_index", std::to_string(index));
        return;
    }
    std::string all;
    for (int32_t i = 0; i < 20; ++i) all += (i ? " " : "") + std::to_string(i == index ? value : puzzleTableValue(i));
    keptText("table values") = all;
}

int32_t Engine::puzzleTableRight(int32_t index) const {
    return hasPuzzleTable() && index >= 0 && index < 20 ? tableWord(boot_.puzzleTable, 0x49 + size_t(index) * 2) : 0;
}

Rect Engine::puzzleTableSource(int32_t value) const {
    if (!hasPuzzleTable() || value < 1 || value > 20) return Rect{};
    const size_t at = 0x73 + size_t(value - 1) * 16;
    Rect r{tableLong(boot_.puzzleTable, at), tableLong(boot_.puzzleTable, at + 4), tableLong(boot_.puzzleTable, at + 8), tableLong(boot_.puzzleTable, at + 12)};
    // (Inclusive, as every rect of the records.)
    if (r.right > r.left && r.bottom > r.top) {
        ++r.right;
        ++r.bottom;
    }
    return r;
}

std::string Engine::puzzleTableCaption(int32_t value) const {
    if (!hasPuzzleTable() || value < 1 || value > 20) return std::string();
    return tableText(boot_.puzzleTable, 0x1b3 + size_t(value - 1) * 1000, 1000);
}

std::string Engine::puzzleTableSoundBase() const { return hasPuzzleTable() ? tableText(boot_.puzzleTable, 2, 33) : std::string(); }

bool Engine::puzzleTableAllRight() const {
    const int32_t n = puzzleTableCount();
    for (int32_t i = 1; i <= n && i < 20; ++i) {
        if (puzzleTableValue(i) != puzzleTableRight(i)) return false;
    }
    return true;
}

// ── the reply marks (games 1 to 10's logic conditions) ──
//
// Games 1 and 6: a conversation's 30 reply marks. A click on reply k
// clears them all and sets k (game 1 also keeps the game's clock at the setting, the others cleared to 0); a
// conversation's start clears them; the conversation waiting for its reply takes the first mark set as the reply;
// condition kind 3 tests mark k at its value (game 1: and the clock since its setting at least the entry's time).
void Engine::clearReplyMarks() {
    if (!has(Feature::replyMarks)) return;
    replyMarks_.fill(replyMarkOff());
    replyMarkMs_.fill(0);
}

void Engine::markReply(int index) {
    if (!has(Feature::replyMarks) || index < 0 || index >= int(replyMarks_.size())) return;
    clearReplyMarks();
    replyMarks_[size_t(index)] = uint8_t(replyMarkOff() + 1);
    if (has(Feature::replyMarkTimes)) replyMarkMs_[size_t(index)] = totalTimeMs_;
}

int Engine::markedReply() const {
    if (!has(Feature::replyMarks)) return -1;
    for (size_t k = 0; k < replyMarks_.size(); ++k) {
        if (replyMarks_[k] == replyMarkOff() + 1) return int(k);
    }
    return -1;
}

bool Engine::logicCondition(int16_t index, uint8_t value, int64_t sinceMs) const {
    const bool kept = has(Feature::replyMarks) && index >= 0 && size_t(index) < replyMarks_.size();
    const uint8_t mark = kept ? replyMarks_[size_t(index)] : replyMarkOff();
    if (mark != value) return false;
    if (!has(Feature::replyMarkTimes)) return true;
    const uint32_t at = kept ? replyMarkMs_[size_t(index)] : 0;
    return int64_t(totalTimeMs_) - int64_t(at) >= sinceMs;
}

bool Engine::flag(int16_t label, uint8_t value) const {
    const int32_t index = flagIndex(label);
    // (Games 17 and 18 read flag -1 as 0, as the originals do: a condition on it at 0 holds.)
    if (index < 0 || size_t(index) >= flags_.size()) {
        return label == -1 && value == 0 && has(Feature::flagMinusOneReadsZero);
    }
    return flags_[size_t(index)] == value;
}

void Engine::setFlag(int16_t label, uint8_t value) {
    const int32_t index = flagIndex(label);
    if (index < 0 || size_t(index) >= flags_.size()) {
        if (label != kNoFlag) KROL_FALLBACK("chunk.state.flag_out_of_range", std::to_string(label));
        return;
    }
    flags_[size_t(index)] = value;
    flagSetBy_[index] = running_;
    // (For the tests' watching only: game 18's side stream writing its own scene flags, swapped in while it runs,
    // changes nothing of the main scene's, so it is not reported as a change.)
    if (streamsSideBySide() && streamIn_ && !streamIn_->main && index >= sceneFlagFirst() && index < sceneFlagFirst() + sceneFlagCount()) return;
    if (running_ != kNoRecord && flagSetters_.size() < 512) flagSetters_.push_back({index, value, running_});
    if (flagChanges_.size() < 4096) flagChanges_.emplace_back(label, value);
    if (has(Feature::recordLists)) runLists();
}

// (Games 1 to 15: at each scene load, before the scene's records, the game's
// won flag (game 1's flag 42, game 2's 32, games 3 to 11 flag 1032, 12 to 15 flag 1001) set writes the original's won
// line into its settings file, once; with that line there and the flag not set, the flag is set. Krolmeister's store
// stands in for the settings file.)
void Engine::wonMarkAtSceneLoad() {
    const int16_t label = int16_t(layout(Layout::wonFlag));
    if (label == 0) return;
    const uint8_t off = replyMarkOff(), on = uint8_t(off + 1);
    if (flag(label, on)) {
        if (wonMark_) return;
        wonMark_ = true;
        if (saves_) saves_->write(kWonMarkName, Bytes{1});
        log("the game won: the won mark kept");
    } else if (flag(label, off) && wonMark_) {
        setFlag(label, on);
    }
}

uint32_t Engine::flagValue(uint32_t number) {
    const int64_t index = number < 0x8000 ? flagIndex(int32_t(number)) : int64_t(number);
    return index >= 0 && size_t(index) < flags_.size() ? flags_[size_t(index)] : 0;
}

bool Engine::hasItem(int16_t item) const {
    return item >= 0 && size_t(item) < items_.size() && items_[size_t(item)];
}

void Engine::addItem(int16_t item, bool news, bool heard) {
    if (item < 0 || size_t(item) >= items_.size()) {
        KROL_FALLBACK("chunk.state.item_out_of_range", std::to_string(item));
        return;
    }
    // (Game 10: its add takes no news word. An item already in the row goes back at once,
    // silent; every other add is news, an item put back from the hand and the viewed item's return included: heard on
    // channel 23 (the boot data's click) and lighting the icon unless the inventory is open.)
    if (has(Feature::summaryWithoutLateNightRules) && boot_.noLateNightSummary) {
        if (items_[size_t(item)]) return;
        news = true;
    }
    const bool cameIn = !items_[size_t(item)];
    if (cameIn) {
        // (Games 1 to 9: an item coming in goes in front of the row; see refreshFrameInventory.)
        // (Games 10 and 11: the same, but while the inventory pop-up is up an item
        // goes last when the pop-up's description asks it (both games' do).)
        // (Game 15: the same, the pop-up's description saying it in its own byte; see
        // BootData::inventoryAddLast.)
        const bool lastWhilePopupOpen = has(Feature::inventoryPopup) && inventoryOpen_ && boot_.inventoryControls.addLastWhileOpen;
        const bool lastByLook = has(Feature::inventoryAddLast) && inventoryOpen_ && boot_.inventoryAddLast;
        if (has(Feature::newItemsFirst) || (has(Feature::inventoryPopup) && !lastWhilePopupOpen) || (has(Feature::inventoryAddLast) && !lastByLook)) {
            itemOrder_.insert(itemOrder_.begin(), item);
        }
        else itemOrder_.push_back(item);
        // (As the original: an item that comes into the inventory is heard, from a record or put back from the hand.
        // Games 10 and 11: only an add that is news is heard; the hand emptied by a puzzle or by
        // another item taken up puts its item back silently.)
        const bool replaysChannel = has(Feature::addNewsReplaysChannel);
        const bool silent = has(Feature::quietPutBack) && !news && !heard;
        if (replaysChannel) {
            // (Games 12 to 15: an add that is news plays channel 23 again, loading
            // nothing: what was last begun there, else what the boot data put there, which is game 12's "OK" sound and
            // the bar buttons' click in games 13 to 15.)
            constexpr int kChannel = 23;
            std::string name;
            uint32_t volume = 100;
            if (const auto last = channelSound_.find(kChannel); last != channelSound_.end()) {
                name = last->second;
                volume = channelVolume_.count(kChannel) ? channelVolume_[kChannel] : 100;
            } else if (itemSound_.channel == kChannel) {
                name = itemSound_.name;
                volume = itemSound_.volume;
            } else {
                for (const BarButton& b : boot_.buttons) {
                    if (b.remarkChannel != kChannel || b.clickSound.empty()) continue;
                    name = b.clickSound;
                    volume = b.remarkVolume;
                    break;
                }
            }
            if (!name.empty() && !silent) playSound(name, kChannel, 1, volume);
        } else if (!itemSound_.name.empty() && !silent) {
            playSound(itemSound_.name, itemSound_.channel, 1, itemSound_.volume);
        }
    }
    // The inventory's icon lights for an item a record adds; not for one put back from the hand.
    // (Game 15: an item already in the row is no news.)
    if (news && !inventoryOpen_ && (cameIn || !has(Feature::itemInRowNoNews))) iconNews_[kInventoryButton] |= 1;
    items_[size_t(item)] = true;
    itemChangedBy_[item] = running_;
    if (heldItem_ == item) heldItem_ = -1;
    if (cameIn && boot_.frameInventory.read && has(Feature::inventoryBox)) frameInventoryItemIn();
}

void Engine::removeItem(int16_t item) {
    if (item >= 0 && size_t(item) < items_.size()) items_[size_t(item)] = false;
    // (Games 17 and 18: the stream the item was opened on, if noted, ends and is no longer its own; see
    // Engine::openItemByKeep.)
    if (has(Feature::itemCloseUpByKeep)) {
        const std::string stream = keptTextOf(itemStreamKey(item));
        if (!stream.empty()) {
            forgetText(itemStreamKey(item));
            endStream(stream);
        }
    }
    // (Games 10 to 12: an item taken away while it is looked at is not given back as its close-up is left.)
    if (has(Feature::lookedItemTakenOut) && item == viewedItem_) viewedItem_ = -1;
    itemChangedBy_[item] = running_;
    const size_t before = itemOrder_.size();
    itemOrder_.erase(std::remove(itemOrder_.begin(), itemOrder_.end(), item), itemOrder_.end());
    if (heldItem_ == item) heldItem_ = -1;
    if (itemOrder_.size() != before && boot_.frameInventory.read && has(Feature::inventoryBox)) frameInventoryItemOut();
}

Engine::CharacterStore& Engine::storeOf(uint8_t character) {
    if (characters_.size() <= character) characters_.resize(size_t(character) + 1);
    CharacterStore& store = characters_[character];
    if (!store.kept) {
        store.kept = true;
        store.items.assign(items_.size(), false);
        store.order.clear();
        store.held = -1;
        store.resources.clear();
        for (const BootData::Resource& r : boot_.resources) store.resources.push_back(double(r.start));
    }
    return store;
}

// Each character has a flag saying whether they are the one played. (Game 15: at a switch and
// at a new game the flags of the list's ten places are cleared, then the one played's set; a place the list leaves
// empty names flag 0, below the game's flags, whose clearing nothing sees. Game 16 the same at a switch and a load, not
// at a new game. Game 17 at the first scene begun after any switch that loads its look, a new
// game's and a load's included; see Engine::loadScene.)
void Engine::setPlayedFlags(uint8_t character) {
    for (size_t i = 0; i < boot_.players.size(); ++i) {
        // (0xFFFF: a character with no such flag, as game 17's tutor.)
        if (boot_.players[i].id != 0 && boot_.players[i].id != 0xFFFF) setFlag({int16_t(boot_.players[i].id), uint8_t(i == character ? 1 : 0)});
    }
}

// As in the original: an item for the hand goes there if the hand is empty, or if the record says it takes the place
// of what is held (which goes back to the inventory); otherwise it goes to the inventory, like an item not meant for
// the hand. (Game 15: an item for a busy hand, not taking its place, goes into the inventory
// silently and with no news; an item not for the hand that is held leaves the hand for the inventory, heard and news;
// every item put in a row goes first in it, the one played's while its pop-up is up excepted (see addItem).)
void Engine::giveItemTo(uint8_t character, int16_t item, bool toHand, bool swaps) {
    if (item < 0) return;
    const bool perCharacter = has(Feature::inventoryPerCharacter);
    if (character == kPlayingCharacter || character == player_) {
        if (perCharacter && !toHand) {
            addItem(item);
            return;
        }
        if (heldItem_ == item) return;
        if (toHand && (heldItem_ == -1 || swaps)) setHeldItem(item);
        else addItem(item, !perCharacter);
        return;
    }
    CharacterStore& store = storeOf(character);
    itemChangedBy_[item] = running_;
    if (size_t(item) >= store.items.size()) store.items.resize(size_t(item) + 1, false);
    const auto putIn = [&](int16_t thing) {
        if (!store.items[size_t(thing)]) {
            if (perCharacter) store.order.insert(store.order.begin(), thing);
            else store.order.push_back(thing);
        }
        store.items[size_t(thing)] = true;
    };
    if (toHand && (store.held == -1 || swaps)) {
        if (store.held != -1 && store.held != item) putIn(store.held);
        store.held = item;
        store.items[size_t(item)] = false;
        store.order.erase(std::remove(store.order.begin(), store.order.end(), item), store.order.end());
        return;
    }
    if (perCharacter && store.held == item) {
        if (toHand) return;
        store.held = -1;
    }
    putIn(item);
}

void Engine::takeItemFrom(uint8_t character, int16_t item) {
    if (character == kPlayingCharacter || character == player_) {
        removeItem(item);
        return;
    }
    CharacterStore& store = storeOf(character);
    itemChangedBy_[item] = running_;
    if (item >= 0 && size_t(item) < store.items.size()) store.items[size_t(item)] = false;
    store.order.erase(std::remove(store.order.begin(), store.order.end(), item), store.order.end());
    if (store.held == item) store.held = -1;
}

bool Engine::characterHasItem(uint8_t character, int16_t item) const {
    if (character == kPlayingCharacter || character == player_) return hasItem(item) || heldItem_ == item;
    if (character >= characters_.size() || !characters_[character].kept || item < 0) return false;
    const CharacterStore& store = characters_[character];
    return (size_t(item) < store.items.size() && store.items[size_t(item)]) || store.held == item;
}

double Engine::characterResource(uint8_t character, size_t index) const {
    if (character == kPlayingCharacter || character == player_ || character >= characters_.size() || !characters_[character].kept) {
        return character == kPlayingCharacter || character == player_ ? resource(index)
                                                                      : (index < boot_.resources.size() ? double(boot_.resources[index].start) : 0.0);
    }
    const std::vector<double>& r = characters_[character].resources;
    return index < r.size() ? r[index] : 0.0;
}

void Engine::setCharacterResource(uint8_t character, size_t index, double value) {
    if (character == kPlayingCharacter || character == player_) {
        setResource(index, value);
        return;
    }
    CharacterStore& store = storeOf(character);
    if (index < store.resources.size()) store.resources[index] = value;
}

void Engine::setHeldItem(int16_t item, bool heard) {
    if (heldItem_ != -1 && heldItem_ != item) {
        const int16_t back = heldItem_;
        heldItem_ = -1;
        addItem(back, false, heard);
    }
    if (item != -1) {
        itemChangedBy_[item] = running_;  // a note for tests: see itemChangedBy
        // An item in the hand is not in the inventory.
        if (size_t(item) < items_.size()) items_[size_t(item)] = false;
        const size_t before = itemOrder_.size();
        itemOrder_.erase(std::remove(itemOrder_.begin(), itemOrder_.end(), item), itemOrder_.end());
        if (itemOrder_.size() != before && boot_.frameInventory.read && has(Feature::inventoryBox)) frameInventoryItemOut();
    }
    heldItem_ = item;
}

double Engine::value(size_t index) const {
    // (Game 16, as in the original: with no end-of-day flag the clock goes back a day at midnight, a count of its
    // own goes up by one, and the count is written into the day value, which the boot summary names as -1; writing
    // the day value sets the count. So the value is what was last written to it and the midnights passed since: kept
    // here as the clock's midnights and the value's lead on them, in the place after the table.)
    if (has(Feature::dayValueLeads) && boot_.endOfDayFlag == kNoFlag && (index == boot_.dayValue || index == 0xFFFF)) {
        const double lead = values_.size() > kValueCount ? values_[kValueCount] : 0.0;
        return lead + double(playerMinutes_ / (24 * 60));
    }
    if (has(Feature::lossCount) && index == kLossValue) return values_.size() > kValueCount + 1 ? values_[kValueCount + 1] : 0.0;
    // (Game 16: a value read for the first time is entered in the table at 0, so the value
    // test's kind 1 walks it too. Marked here for the records' reads as they run. Outside the records only the table's
    // binding re-send reads values (see enterBoundValues); the panels' drawing here asks
    // a value without entering it.)
    if (has(Feature::boundItemValues) && runningRecords_ && index < kValueCount) writtenValues_.insert(index);
    return index < kValueCount && index < values_.size() ? values_[index] : has(Feature::valuesReadZero) ? 0.0 : kNoValue;
}

void Engine::enterBoundValues() {
    // (Game 16, with its interface library: as each panel is read the library sends event 18
    // for each of its controls, and a control's event-18 action to Engine_Index (type 12, with a value's number) binds
    // that value to it in the table. The table's re-send then reads every bound value, entering it, and hands it to
    // its control: after the interface's load (at a look's change) and after a saved game's table is read. A new
    // game's interface load comes before the new game's emptying of the table, so a new game enters none.)
    if (!has(Feature::boundItemValues)) return;
    const auto bind = [&](const ndui::Control& c) {
        for (const ndui::Action& a : c.actions) {
            if (a.cause == ndui::kOnDraw && a.type == ndui::kSet && a.victim == "Engine_Index" && a.value >= 0 && size_t(a.value) < kValueCount) {
                writtenValues_.insert(size_t(a.value));
            }
        }
    };
    for (const ndui::Panel& p : panels_.all()) {
        bind(p.back);
        for (const ndui::Control& c : p.children) {
            bind(c);
            for (const ndui::Control& part : c.parts) bind(part);
        }
    }
    // (A control bound by a kind-4 inventory button's click (PanelHost::panelAction) is re-sent its value too: its
    // value entered and handed to it, which game 16's library's inventory button takes as its text, the value cut to
    // a whole number in the library's own form (read from the package: a package that does not place it
    // shows nothing). Game 16's one such item is item 30.)
    for (const auto& [name, index] : clickBinds_) {
        writtenValues_.insert(index);
        if (ndui::Control* c = panels_.control(name)) {
            if (c->kind == ndui::Kind::InvButton) {
                c->text = fillValueForm(placedText("panel-values", "inventory_count"), {}, std::trunc(double(value(index))));
            }
        }
    }
}

void Engine::setValue(size_t index, double v) {
    if (has(Feature::dayValueLeads) && boot_.endOfDayFlag == kNoFlag && (index == boot_.dayValue || index == 0xFFFF)) {
        if (values_.size() > kValueCount) values_[kValueCount] = std::trunc(v) - double(playerMinutes_ / (24 * 60));
        return;
    }
    if (has(Feature::boundItemValues)) writtenValues_.insert(index);
    if (has(Feature::lossCount) && index == kLossValue) {
        if (values_.size() > kValueCount + 1) values_[kValueCount + 1] = v;
        return;
    }
    if (index < kValueCount && index < values_.size()) values_[index] = v;
}

uint32_t Engine::sceneCount(uint16_t scene) const {
    auto it = sceneCounts_.find(scene);
    return it == sceneCounts_.end() ? 0 : it->second;
}

bool Engine::isDaytime() const {
    const uint32_t now = playerMinutes();
    // (Games 2 to 5: the day is 6:00 to 17:59 by the clock, whatever the summary holds.)
    if (has(Feature::daytimeSixToSixPm)) {
        const uint32_t minuteOfDay = now % (24 * 60);
        return minuteOfDay >= 6 * 60 && minuteOfDay <= 18 * 60 - 1;
    }
    return now >= boot_.dayStartMinutes && now <= boot_.dayEndMinutes;
}

// (Games V01 and 1: each frame's clock step, after the minute's carry, writes the time of day word
// from the clock's hours and minutes: 7:00 to 18:00 day (0); 19:00 to 23:59 and 0:00 to 6:00 night (1); the rest, the
// hours between, 2. The bounds are the original's own.)
int Engine::timeOfDay() const {
    const uint32_t now = playerMinutes() % (24 * 60);
    if (now >= 420 && now <= 1080) return 0;
    if ((now >= 1140 && now <= 1439) || now <= 360) return 1;
    return 2;
}

bool Engine::takeTap() {
    const bool tap = tapPending_;
    tapPending_ = false;
    return tap;
}

}  // namespace krol::game
