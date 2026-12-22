// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <ctime>

#include "../../game/picture_files.h"
#include "../records/records.h"

namespace krol::game {

// ── saved games ─────────────────────────────────────────────────────────

namespace {

constexpr char kSaveMagic[8] = {'K', 'R', 'O', 'L', 'S', 'A', 'V', 'E'};
// 2 adds the bar icons' standing; 3 the tasks the player has ticked; 4 the phone's directory; 5 its
// links and mail; 6 what each timer is waiting to do; 10 the resources, the items' changed remarks and the
// timers' further times; 11 where the car is on the driving map; 17 the random states, the panels' display
// state, and each active record's mid-play puzzle state; 19 game 18's scene streams; 23 game 15's item remark
// overrides' sound descriptions; 26 game 1's film window's entry top; 27 game V01's palette indexes; 29 game 15's
// characters' looks; 30 the notebook's lists; 31 each record state's scene and place in that scene
constexpr uint32_t kSaveVersion = 31;

void put32(Bytes& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
}

}  // namespace

// ── writing a saved game ─────────────────────────────────────────────────

Bytes Engine::save() const {
    Bytes out(kSaveMagic, kSaveMagic + 8);
    put32(out, kSaveVersion);
    // If a scene change is under way, the scene being entered is the one to come back to.
    const SceneChange& here = loading_ ? next_ : current_;
    for (const SceneChange* s : {&here, &pushedScene_}) {
        put32(out, s->scene);
        put32(out, s->frame);
        put32(out, s->verticalOffset);
    }
    put32(out, uint32_t(int32_t(heldItem_)));
    put32(out, difficulty_);
    put32(out, playerMinutes_);
    put32(out, minuteProgressMs_);
    put32(out, totalTimeMs_);
    put32(out, uint32_t(flags_.size()));
    out.insert(out.end(), flags_.begin(), flags_.end());
    put32(out, uint32_t(items_.size()));
    for (bool have : items_) out.push_back(have ? 1 : 0);
    put32(out, uint32_t(itemOrder_.size()));
    for (int16_t item : itemOrder_) put32(out, uint32_t(int32_t(item)));
    put32(out, uint32_t(values_.size()));
    // thousandths keep combined values exact enough
    for (double v : values_) put32(out, uint32_t(int32_t(v * 1000.0)));
    put32(out, uint32_t(timers_.size()));
    auto putString = [&](const std::string& text) {
        put32(out, uint32_t(text.size()));
        out.insert(out.end(), text.begin(), text.end());
    };
    for (const Timer& t : timers_) {
        put32(out, t.state);
        put32(out, t.elapsedMs);
        put32(out, t.fired ? 1 : 0);
        put32(out, t.targetMs);
        putString(t.sound);
        putString(t.textKey);
        putString(t.text);
        put32(out, t.channel);
        put32(out, t.volume);
        put32(out, t.loops);
        put32(out, uint32_t(t.flags.size()));
        for (const auto& [flag, value] : t.flags) {
            put32(out, uint32_t(int32_t(flag)));
            put32(out, uint32_t(int32_t(value)));
        }
    }
    put32(out, uint32_t(sceneCounts_.size()));
    for (const auto& [scene, count] : sceneCounts_) {
        put32(out, scene);
        put32(out, count);
    }
    for (const IconState& icon : icons_) {
        put32(out, uint32_t(icon.rule));
        put32(out, uint32_t(icon.offIn.size()));
        for (const auto& [first, last] : icon.offIn) {
            put32(out, first);
            put32(out, last);
        }
    }
    put32(out, uint32_t(tickedTasks_.size()));
    for (const std::string& key : tickedTasks_) {
        put32(out, uint32_t(key.size()));
        out.insert(out.end(), key.begin(), key.end());
    }
    put32(out, uint32_t(phone_.contacts().size()));
    for (const Phone::Contact& c : phone_.contacts()) {
        out.insert(out.end(), c.digits.begin(), c.digits.end());
        put32(out, c.scene);
        put32(out, c.tag);
        put32(out, uint32_t(c.name.size()));
        out.insert(out.end(), c.name.begin(), c.name.end());
    }
    auto putText = [&](const std::string& s) {
        put32(out, uint32_t(s.size()));
        out.insert(out.end(), s.begin(), s.end());
    };
    put32(out, uint32_t(phone_.links().size()));
    for (const std::string& key : phone_.links()) putText(key);
    put32(out, uint32_t(phone_.mail().size()));
    for (const Phone::Mail& m : phone_.mail()) {
        putText(m.heading);
        putText(m.body);
    }
    for (const IconState& icon : icons_) {
        for (size_t i = 0; i < icon.offIn.size(); ++i) put32(out, i < icon.remark.size() ? icon.remark[i] : 13);
    }
    for (uint8_t news : iconNews_) put32(out, news);
    put32(out, phone_.news());
    for (size_t i = 0; i < phone_.links().size(); ++i) {
        put32(out, uint32_t(i < phone_.linkPages().size() ? phone_.linkPages()[i] : -1));
        put32(out, uint32_t(int32_t(i < phone_.linkFlags().size() ? phone_.linkFlags()[i] : -1)));
    }
    for (const Phone::Mail& m : phone_.mail()) put32(out, uint32_t(int32_t(m.flag)));
    // The notebook's entries seen so far, so that a new one is told apart after loading.
    put32(out, knownEntriesFresh_ ? 1 : 0);
    put32(out, uint32_t(knownEntries_.size()));
    for (const std::string& known : knownEntries_) putString(known);
    put32(out, uint32_t(resourceValues_.size()));
    for (double v : resourceValues_) {
        uint64_t bits = 0;
        std::memcpy(&bits, &v, 8);
        put32(out, uint32_t(bits));
        put32(out, uint32_t(bits >> 32));
    }
    put32(out, uint32_t(itemRemarks_.size()));
    for (const auto& [item, sound] : itemRemarks_) {
        put32(out, uint32_t(int32_t(item)));
        putString(sound);
    }
    // Where the car was left on the driving map (kept under names beginning "car "). (Game 12:
    // the car's place is no part of a saved game; loading one resets it, as a new game does.)
    // (Game 14: the torn picture's boards, the letter grid's marks and the decoder's kept line
    // are in the saved game's block too.)
    const bool keepsCar = has(Feature::carKeptInSave);
    const auto saved = [&](const std::string& name) {
        if (keepsCar && name.rfind("car ", 0) == 0) return true;
        return has(Feature::puzzleMemorySaved) && (name.rfind("torn picture ", 0) == 0 || name.rfind("letter grid mark ", 0) == 0 ||
                                        name.rfind("decoder line ", 0) == 0);
    };
    uint32_t carFacts = 0;
    for (const auto& [name, value] : remembered_) carFacts += saved(name) ? 1 : 0;
    put32(out, carFacts);
    for (const auto& [name, value] : remembered_) {
        if (!saved(name)) continue;
        putString(name);
        put32(out, uint32_t(value));
    }
    for (const Timer& t : timers_) {
        put32(out, uint32_t(t.alarms.size()));
        for (const Timer::Alarm& a : t.alarms) {
            put32(out, a.atMs);
            put32(out, (a.clears ? 1u : 0u) | (a.fired ? 2u : 0u) | (a.set ? 0u : 4u));  // (4: of no kind yet)
            for (const std::string& sound : a.sounds) putString(sound);
            put32(out, a.channel);
            put32(out, a.volume);
            put32(out, uint32_t(a.flags.size()));
            for (const auto& [flag, value] : a.flags) {
                put32(out, uint32_t(int32_t(flag)));
                put32(out, uint32_t(int32_t(value)));
            }
        }
    }
    // The item being looked at and the scene its close-up is come back from.
    put32(out, uint32_t(int32_t(viewedItem_)));
    put32(out, viewReturn_.scene);
    put32(out, viewReturn_.frame);
    put32(out, viewReturn_.verticalOffset);
    // The later phone: its battery and signal, and the pictures its camera has taken.
    put32(out, (phone_.batteryLow() ? 1u : 0u) | (phone_.noSignal() ? 2u : 0u));
    put32(out, uint32_t(phone_.pictures().size()));
    for (const Phone::Picture& pic : phone_.pictures()) {
        put32(out, pic.sent ? 1 : 0);
        put32(out, uint32_t(pic.subjects.size()));
        for (int16_t s : pic.subjects) put32(out, uint32_t(int32_t(s)));
        const Surface empty;
        const Surface& image = pic.image ? *pic.image : empty;
        put32(out, uint32_t(image.width));
        put32(out, uint32_t(image.height));
        for (uint32_t pixel : image.pixels) put32(out, pixel);
    }
    // The character being played, and what each of the others carries.
    put32(out, player_);
    put32(out, uint32_t(characters_.size()));
    for (size_t index = 0; index < characters_.size(); ++index) {
        const CharacterStore& c = characters_[index];
        // (Bit 1 the character played before, bit 2 saying bit 1 is written; saves before it read as played when kept.
        // Bit 3: the character's own notebook follows (game 15's, see characterNotebooks_; the one played's as it
        // stands); saves before it keep none for the others.)
        put32(out, (c.kept ? 1u : 0u) | (c.played ? 2u : 0u) | 4u | 8u);
        put32(out, uint32_t(int32_t(c.held)));
        put32(out, uint32_t(c.items.size()));
        for (bool have : c.items) out.push_back(have ? 1 : 0);
        put32(out, uint32_t(c.order.size()));
        for (int16_t item : c.order) put32(out, uint32_t(int32_t(item)));
        put32(out, uint32_t(c.resources.size()));
        for (double v : c.resources) {
            uint64_t bits = 0;
            std::memcpy(&bits, &v, 8);
            put32(out, uint32_t(bits));
            put32(out, uint32_t(bits >> 32));
        }
        CharacterNotebook notebook;
        if (has(Feature::notebookPerCharacter) && index == player_) {
            notebook = {lists_, tickedTasks_, knownEntries_};
            if (tasksAside_) notebook.lists[3] = *tasksAside_;
        } else if (has(Feature::notebookPerCharacter) && index < characterNotebooks_.size()) {
            notebook = characterNotebooks_[index];
        }
        put32(out, uint32_t(notebook.lists.size()));
        for (const auto& [list, entries] : notebook.lists) {
            put32(out, list);
            put32(out, uint32_t(entries.size()));
            for (const ListEntry& e : entries) {
                putString(e.key);
                put32(out, e.mark);
                put32(out, uint32_t(int32_t(e.flag)));
            }
        }
        put32(out, uint32_t(notebook.ticked.size()));
        for (const std::string& key : notebook.ticked) putString(key);
        put32(out, uint32_t(notebook.known.size()));
        for (const std::string& known : notebook.known) putString(known);
    }
    put32(out, uint32_t(keptText_.size()));
    for (const auto& [name, text] : keptText_) {
        putString(name);
        putString(text);
    }
    // (Version 15: game 17's scenes known by name, its side streams and its watches on the main stream.)
    put32(out, uint32_t(namedScenes_.size()));
    for (const auto& [number, name] : namedScenes_) {
        put32(out, number);
        putString(name);
    }
    put32(out, uint32_t(streams_.size()));
    for (const SideStream& st : streams_) {
        putString(st.name);
        put32(out, st.main.scene);
        put32(out, st.main.frame);
        put32(out, st.main.verticalOffset);
    }
    put32(out, uint32_t(mainWatches_.size()));
    for (const auto& [flag, value] : mainWatches_) {
        put32(out, uint32_t(int32_t(flag)));
        put32(out, value);
    }
    // (Version 16: game 17's collections, and those its scene's records delete when they go.)
    put32(out, uint32_t(collections_.size()));
    for (const auto& [name, c] : collections_) {
        putString(name);
        put32(out, c.kind);
        put32(out, c.most);
        put32(out, uint32_t(c.items.size()));
        for (const std::string& item : c.items) putString(item);
    }
    put32(out, uint32_t(collectionsOfScene_.size()));
    for (const std::string& name : collectionsOfScene_) putString(name);
    // (Version 17: the game's random states, the panels' current display state, and each active record's
    // mid-play puzzle state. Old saves (version <= 16) restore correctly without these.)
    {
        std::ostringstream ss;
        ss << random_;
        const std::string rng = ss.str();
        put32(out, uint32_t(rng.size()));
        out.insert(out.end(), rng.begin(), rng.end());
    }
    {
        std::ostringstream ss;
        ss << musicRandom_;
        const std::string rng = ss.str();
        put32(out, uint32_t(rng.size()));
        out.insert(out.end(), rng.begin(), rng.end());
    }
    const std::vector<ndui::Panel>& pv = panels_.all();
    put32(out, uint32_t(pv.size()));
    for (const ndui::Panel& p : pv) {
        put32(out, uint32_t(int32_t(p.shown)));
        put32(out, p.input ? 1u : 0u);
        put32(out, uint32_t(int32_t(p.scrolled)));
        put32(out, uint32_t(p.children.size()));
        for (const ndui::Control& c : p.children) {
            put32(out, c.visible ? 1u : 0u);
            put32(out, c.enabled ? 1u : 0u);
            put32(out, c.checked ? 1u : 0u);
            put32(out, uint32_t(int32_t(c.value)));
        }
    }
    putString(panels_.focus());
    put32(out, uint32_t(records_.size()));
    for (const auto& r : records_) {
        const Bytes rs = r->saveState();
        // (Each state under its record's own scene and place in that scene: see loadScene.)
        put32(out, (uint32_t(r->fromScene) << 16) | r->fromIndex);
        put32(out, uint32_t(rs.size()));
        out.insert(out.end(), rs.begin(), rs.end());
    }
    // (Version 18 on: a begin record for each side stream, written for the layout and not used.)
    for (const SideStream& st : streams_) {
        put32(out, st.launcher);
    }
    // (Version 19, games 17 and 18: the scene streams in the list's order, each with its scene, as the original's
    // stream manager keeps them in a saved game (game 17's is game 18's); their scenes are read afresh on a load.)
    uint32_t streams = 0;
    for (const auto& s : parallelStreams_) streams += s->ended ? 0 : 1;
    put32(out, streams);
    for (const auto& s : parallelStreams_) {
        if (s->ended) continue;
        const SceneChange& at = s->loading ? s->next : s->current;
        put32(out, s->main ? 1u : 0u);
        putString(s->name);
        putString(s->parent);
        put32(out, uint32_t(s->depth));
        put32(out, s->blocks ? 1u : 0u);
        put32(out, s->mode | (s->reloadsParent ? 0x100u : 0u));  // (the end's reload of the parent: bit 8)
        put32(out, s->main ? 0u : uint32_t(at.scene));
        put32(out, s->main ? 0u : uint32_t(at.frame));
    }
    // (Version 20: each phone entry's word, flag and value, in the entries' order above.)
    put32(out, uint32_t(phone_.contacts().size()));
    for (const Phone::Contact& c : phone_.contacts()) {
        put32(out, c.sceneWord);
        put32(out, uint32_t(int32_t(c.flag)));
        put32(out, uint32_t(int32_t(c.value)));
    }
    put32(out, uint32_t(dayCount_));  // (version 20: game 14's count of days)
    // (Version 20: the phones of the characters not being played, as game 15 keeps all three in a saved
    // game: each one's directory, links, messages and what is new.)
    put32(out, uint32_t(phones_.size()));
    for (size_t i = 0; i < phones_.size(); ++i) {
        const Phone& p = phones_[i];
        const bool kept = i != player_ && has(Feature::phonePerCharacter);
        put32(out, kept ? 1u : 0u);
        if (!kept) continue;
        put32(out, uint32_t(p.contacts().size()));
        for (const Phone::Contact& c : p.contacts()) {
            out.insert(out.end(), c.digits.begin(), c.digits.end());
            put32(out, c.scene);
            put32(out, c.tag);
            putString(c.name);
            put32(out, c.sceneWord);
            put32(out, uint32_t(int32_t(c.flag)));
            put32(out, uint32_t(int32_t(c.value)));
        }
        put32(out, uint32_t(p.links().size()));
        for (size_t k = 0; k < p.links().size(); ++k) {
            putString(p.links()[k]);
            put32(out, uint32_t(k < p.linkPages().size() ? p.linkPages()[k] : -1));
            put32(out, uint32_t(int32_t(k < p.linkFlags().size() ? p.linkFlags()[k] : -1)));
        }
        put32(out, uint32_t(p.mail().size()));
        for (const Phone::Mail& m : p.mail()) {
            putString(m.heading);
            putString(m.body);
            put32(out, uint32_t(int32_t(m.flag)));
        }
        put32(out, p.news());
    }
    // (Version 20: game 16's lists of films left under a name and not yet taken, and game 17's and 18's film
    // commands left so, which they keep in a saved game.)
    const bool keepsFilmLists = has(Feature::filmLists);
    put32(out, keepsFilmLists ? uint32_t(filmLists_.size()) : 0u);
    for (const auto& [name, list] : filmLists_) {
        if (!keepsFilmLists) break;
        putString(name);
        put32(out, uint32_t(list.size()));
        for (const std::string& film : list) putString(film);
    }
    // (Version 20: game 16's values written so far.)
    put32(out, uint32_t(writtenValues_.size()));
    for (size_t i : writtenValues_) put32(out, uint32_t(i));
    // (Version 20: game 16's journal and task list entries, in the order they were added.)
    put32(out, uint32_t(journalOrder_.size()));
    for (const auto& [page, entry] : journalOrder_) {
        putString(page);
        putString(entry);
    }
    put32(out, uint32_t(madeEntries_[1].size()));
    for (const std::string& key : madeEntries_[1]) {
        putString(key);
        const auto flag = taskFlags_.find(key);
        put32(out, uint32_t(int32_t(flag != taskFlags_.end() ? flag->second : kNoFlag)));
    }
    // (Version 21: the scene's continue-sound word, which game 11 keeps in a saved game and its load
    // acts on.)
    put32(out, here.continueSound ? 1u : 0u);
    // (Version 22: game 14's matching game's five-row table of scores, which it keeps in a saved game.)
    for (const ScoreRow& row : matchScores_) {
        putString(row.first);
        put32(out, uint32_t(row.second));
    }
    // (Version 23: game 15's item remark overrides' sound descriptions beside their names, which it keeps
    // with the overrides.)
    put32(out, uint32_t(remarkSounds_.size()));
    for (const auto& [key, sound] : remarkSounds_) {
        put32(out, uint32_t(int32_t(key)));
        put32(out, sound.channel);
        put32(out, sound.loops);
        put32(out, sound.volume);
        put32(out, uint32_t(int32_t(sound.pan)));
    }
    // (Version 24: the phone's messages' opened marks, beside its messages, which games 10 and 11 keep with them.)
    put32(out, uint32_t(phone_.mail().size()));
    for (const Phone::Mail& m : phone_.mail()) put32(out, m.opened ? 1u : 0u);
    // (Version 25: games 1 to 10's reply marks (the logic conditions) and when each was set, which they keep
    // in a saved game.)
    for (size_t k = 0; k < replyMarks_.size(); ++k) {
        put32(out, replyMarks_[k]);
        put32(out, replyMarkMs_[k]);
    }
    // (Version 26: game 1's film window's entry top, which it keeps in a saved game beside the window itself
    // (the scene's vertical offset); see placeFilmWindow.)
    put32(out, uint32_t(filmWindow_.startTop));
    // (Version 27: game V01's palette index in use, the one the next scene load takes and whether that load puts it
    // in force, which it keeps in a saved game with the scene's block.)
    put32(out, uint32_t(paletteIndex_) | (uint32_t(nextPaletteIndex_) << 16));
    put32(out, appliesPalette_ ? 1u : 0u);
    // (Version 28: game V01's time in the scene (its second count, which a condition can test), which it keeps
    // in a saved game and its load's scene load leaves as saved.)
    put32(out, sceneTimeMs_);
    // (Version 29: game 15's look of each character (empty: its default), which it keeps in a saved game
    // with the rest of its game block.)
    put32(out, uint32_t(chosenLooks_.size()));
    for (const std::string& look : chosenLooks_) putString(look);
    // (Version 30: the notebook's lists as they stand, each entry's key, mark and flag; see listsInSave.)
    put32(out, uint32_t(lists_.size()));
    for (const auto& [list, entries] : lists_) {
        put32(out, list);
        put32(out, uint32_t(entries.size()));
        for (const ListEntry& e : entries) {
            putString(e.key);
            put32(out, e.mark);
            put32(out, uint32_t(int32_t(e.flag)));
        }
    }
    return out;
}

// ── reading a saved game back ────────────────────────────────────────────

void Engine::restore(const Bytes& saved) {
    windowDisabled_ = false;  // (a load lets a game held by a dialog go on)
    lostToSecondChance_ = false;  // (a game put back is not the one just lost)
    if (has(Feature::clockAwayAtLoad)) frameClock_ = FrameClock{};  // (game 2: a load puts its clock away)
    // (Games 1 to 9: a load empties the scene, which clears the main-rendering
    // word, and the first scene entered after it sets the word again; it is not kept in the saved game.)
    if (rendersByRecordWordsKeepScreen()) mainRendering_ = true;
    // (Games 17 and 18: a caption is a record of the scene that shows it, and a load ends the scenes, so the words up
    // go with them.)
    if (has(Feature::captionEndsAtLoad)) {
        caption_.clear();
        captionLasting_ = false;
        captionMs_ = 0;
    }
    In in(saved);
    if (saved.size() < 12 || std::memcmp(saved.data(), kSaveMagic, 8) != 0) throw Error("This is not a saved game.");
    in.skip(8);
    const uint32_t version = in.u32();
    if (version < 1 || version > kSaveVersion) throw Error("This saved game was made by a different version of the app.");
    SceneChange here, pushed;
    for (SceneChange* s : {&here, &pushed}) {
        s->scene = uint16_t(in.u32());
        s->frame = uint16_t(in.u32());
        s->verticalOffset = uint16_t(in.u32());
    }
    // (A game loaded begins in silence: what was playing belongs to the game left, and the scene loaded starts its
    // own. Sounds kept playing across a load also made a game put back differ from one that had gone on.)
    // (Games 10 and 11: the load itself stops no sound. Channels above 13 play on; channels
    // 0 to 13, held while the menu is up, are stopped by the loaded scene's entry only when the saved scene's
    // continue-sound word is 0, and otherwise play on from where they were held once the menu goes; the menu
    // screen's own music is stopped as the menu is left. Games 12 to 15 the same.)
    // (Game 16: the load stops and unloads channels 0 to 13 only; the others play on.)
    // (Games 3 to 9: as
    // games 10 and 11, the load stops no sound and the loaded scene's entry stops channels 0 to 13 when the saved
    // continue-sound word is 0. The one further channel that entry stops is the menu sound's, stopped as the menu
    // screen closes.)
    // (Games 1 and 2: the same, the entry stopping channels 0 to 8 and the
    // ambient sound's; see Engine::loadScene.)
    const bool keepsSounds = has(Feature::loadKeepsSounds);
    if (has(Feature::loadStopsSceneChannels)) {
        for (int c = 0; c < kSceneSoundChannels; ++c) mixer_.stop(c);
    } else if (!keepsSounds) {
        mixer_.stopAll();
    }
    startKeepsSounds_ = keepsSounds;
    // (Games 12 to 15: the cell phone's scene word is neither saved nor cleared by a load;
    // it stays as it was. Only the phone's own routines and the new game's reset write it.)
    const bool phoneSceneWasUp = phoneSceneUp_;
    // (Game V01: the item in hand and the inventory box's own state (curtains, slider) are in
    // neither of the blocks its saved game holds; a load with a game under way leaves them as they were, one with none
    // first sets up a new game, the hand empty and the box shut.)
    const bool keepsHand = has(Feature::handKeptAtLoad) && gameUnderWay_;
    const int16_t handBefore = heldItem_;
    const FrameInventoryRun boxBefore = frameInventoryRun_;
    // (Game V01: the text box's state is in neither block either; kept the same way. The
    // scene load that follows takes its words down.)
    FrameTextRun textBefore = std::move(frameText_);
    start();
    if (has(Feature::phoneSceneKept)) phoneSceneUp_ = phoneSceneWasUp;
    startKeepsSounds_ = false;
    unsaved_ = false;
    justRestored_ = true;
    heldItem_ = int16_t(in.s32());
    if (has(Feature::handKeptAtLoad)) heldItem_ = keepsHand ? handBefore : int16_t(-1);
    if (keepsHand) frameInventoryRun_ = boxBefore;
    if (keepsHand) frameText_ = std::move(textBefore);
    else frameText_.page = std::move(textBefore.page);
    difficulty_ = uint16_t(in.u32());
    playerMinutes_ = in.u32();
    minuteProgressMs_ = in.u32();
    // (Game V01: the clock's real-time marks come back with the saved block, but the scene
    // load that follows, seeing the load's mark, sets them anew from the moment it runs, before any step of the clocks:
    // no time since the save is added, and the next minute comes a whole minute after the load.)
    if (has(Feature::minuteRestartsAtLoad)) minuteProgressMs_ = 0;
    totalTimeMs_ = in.u32();
    const auto count = [&](size_t limit) {
        const uint32_t n = in.u32();
        if (n > limit) {
            throw Error("The saved game is damaged. (A count of " + std::to_string(n) + " where at most " + std::to_string(limit) +
                        " is read, at byte " + std::to_string(in.pos() - 4) + ".)");
        }
        return size_t(n);
    };
    size_t n = count(1 << 16);
    for (size_t i = 0; i < n; ++i) {
        const uint8_t v = in.u8();
        if (i < flags_.size()) flags_[i] = v;
    }
    n = count(1 << 16);
    for (size_t i = 0; i < n; ++i) {
        const bool v = in.u8() != 0;
        if (i < items_.size()) items_[i] = v;
    }
    n = count(1 << 16);
    itemOrder_.clear();
    for (size_t i = 0; i < n; ++i) itemOrder_.push_back(int16_t(in.s32()));
    frameInventoryLoaded();  // (games 1 to 9: the box set afresh and the row rebuilt, as their load does)
    n = count(1 << 16);
    for (size_t i = 0; i < n; ++i) {
        const double v = in.s32() / 1000.0;
        if (i < values_.size()) values_[i] = v;
    }
    n = count(1 << 16);
    for (size_t i = 0; i < n; ++i) {
        Timer t;
        t.state = uint8_t(in.u32());  // before version 6 this was 1 for a timer that was counting
        t.elapsedMs = in.u32();
        if (version >= 6) {
            auto getString = [&]() {
                const size_t length = count(1 << 10);
                std::string text;
                for (size_t ch = 0; ch < length; ++ch) text.push_back(char(in.u8()));
                return text;
            };
            t.fired = in.u32() != 0;
            t.targetMs = in.u32();
            t.sound = getString();
            t.textKey = getString();
            t.text = getString();
            t.channel = uint16_t(in.u32());
            t.volume = uint16_t(in.u32());
            t.loops = in.u32();
            const size_t flags = count(1 << 12);
            for (size_t f = 0; f < flags; ++f) {
                const int16_t flag = int16_t(int32_t(in.u32()));
                t.flags.emplace_back(flag, int16_t(int32_t(in.u32())));
            }
        }
        if (i < timers_.size()) timers_[i] = t;
    }
    n = count(1 << 20);
    for (size_t i = 0; i < n; ++i) {
        const uint16_t scene = uint16_t(in.u32());
        sceneCounts_[scene] = in.u32();
    }
    for (IconState& icon : icons_) icon = IconState{};
    // Saves of a version before 10 hold five icons, later ones six.
    const size_t iconsSaved = version >= 10 ? icons_.size() : 5;
    if (version >= 2) {
        for (size_t which = 0; which < iconsSaved; ++which) {
            IconState& icon = icons_[which];
            icon.rule = IconRule(std::min<uint32_t>(in.u32(), uint32_t(IconRule::On)));
            n = count(1 << 10);
            for (size_t i = 0; i < n; ++i) {
                const uint16_t first = uint16_t(in.u32());
                icon.offIn.emplace_back(first, uint16_t(in.u32()));
            }
        }
    }
    tickedTasks_.clear();
    if (version >= 3) {
        n = count(1 << 12);
        for (size_t i = 0; i < n; ++i) {
            const size_t length = count(1 << 12);
            std::string key;
            for (size_t c = 0; c < length; ++c) key.push_back(char(in.u8()));
            tickedTasks_.insert(key);
        }
    }
    std::vector<Phone::Contact> contacts;
    if (version >= 4) {
        n = count(1 << 12);
        for (size_t i = 0; i < n; ++i) {
            Phone::Contact c;
            for (uint8_t& d : c.digits) d = in.u8();
            c.scene = uint16_t(in.u32());
            c.tag = uint16_t(in.u32());
            const size_t length = count(1 << 12);
            for (size_t ch = 0; ch < length; ++ch) c.name.push_back(char(in.u8()));
            contacts.push_back(c);
        }
    }
    std::vector<std::string> links;
    std::vector<Phone::Mail> mail;
    if (version >= 5) {
        auto getText = [&]() {
            const size_t length = count(1 << 12);
            std::string s;
            for (size_t ch = 0; ch < length; ++ch) s.push_back(char(in.u8()));
            return s;
        };
        n = count(1 << 12);
        for (size_t i = 0; i < n; ++i) links.push_back(getText());
        n = count(1 << 12);
        for (size_t i = 0; i < n; ++i) {
            Phone::Mail m;
            m.heading = getText();
            m.body = getText();
            mail.push_back(m);
        }
    }
    phone_.setOnline(std::move(links), std::move(mail));
    iconNews_.fill(0);
    phone_.setNews(0);
    knownEntries_.clear();
    held_.clear();
    knownEntriesFresh_ = false;
    for (IconState& icon : icons_) icon.remark.assign(icon.offIn.size(), 13);
    if (version >= 7) {
        for (size_t which = 0; which < iconsSaved; ++which) {
            for (uint8_t& how : icons_[which].remark) how = uint8_t(in.u32());
        }
        for (uint8_t& news : iconNews_) news = uint8_t(in.u32());
        phone_.setNews(uint8_t(in.u32()));
    }
    if (version >= 8) {
        std::vector<int32_t> pages;
        std::vector<int16_t> flags;
        for (size_t i = 0; i < phone_.links().size(); ++i) {
            pages.push_back(int32_t(in.u32()));
            flags.push_back(int16_t(int32_t(in.u32())));
        }
        phone_.setLinkInfo(std::move(pages), std::move(flags));
        std::vector<Phone::Mail> kept = phone_.mail();
        for (Phone::Mail& m : kept) m.flag = int16_t(int32_t(in.u32()));
        const std::vector<std::string> links = phone_.links();
        const std::vector<int32_t> p = phone_.linkPages();
        const std::vector<int16_t> f = phone_.linkFlags();
        const uint8_t news = phone_.news();
        phone_.setOnline(links, std::move(kept));
        phone_.setLinkInfo(p, f);
        phone_.setNews(news);
    }
    if (version >= 9) {
        knownEntriesFresh_ = in.u32() != 0;
        const uint32_t count = in.u32();
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t length = in.u32();
            std::string known;
            for (uint32_t k = 0; k < length; ++k) known.push_back(char(in.u8()));
            knownEntries_.push_back(std::move(known));
        }
    }
    if (version >= 10) {
        // (A kept text may hold a whole page: game 6's autotext surfaces keep what they show.)
        auto getString = [&]() {
            const size_t length = count(1 << 16);
            std::string text;
            for (size_t ch = 0; ch < length; ++ch) text.push_back(char(in.u8()));
            return text;
        };
        n = count(1 << 12);
        for (size_t i = 0; i < n; ++i) {
            uint64_t bits = in.u32();
            bits |= uint64_t(in.u32()) << 32;
            double v = 0;
            std::memcpy(&v, &bits, 8);
            if (i < resourceValues_.size()) resourceValues_[i] = v;
        }
        n = count(1 << 10);
        for (size_t i = 0; i < n; ++i) {
            const int16_t item = int16_t(in.s32());
            itemRemarks_[item] = getString();
        }
        if (version >= 11) {
            // (Many puzzles keep numbers here, a board's places among them: a long game holds hundreds.)
            n = count(1 << 16);
            for (size_t i = 0; i < n; ++i) {
                const std::string name = getString();
                const int32_t value = in.s32();
                if (!has(Feature::carKeptInSave) && name.rfind("car ", 0) == 0) continue;  // (see the writing: not kept)
                remembered_[name] = value;
            }
        }
        for (Timer& t : timers_) {
            n = count(1 << 12);
            for (size_t i = 0; i < n; ++i) {
                Timer::Alarm a;
                a.atMs = in.u32();
                const uint32_t bits = in.u32();
                a.clears = (bits & 1) != 0;
                a.fired = (bits & 2) != 0;
                a.set = (bits & 4) == 0;
                for (std::string& sound : a.sounds) sound = getString();
                a.channel = uint16_t(in.u32());
                a.volume = uint16_t(in.u32());
                const size_t flags = count(1 << 12);
                for (size_t f = 0; f < flags; ++f) {
                    const int16_t flag = int16_t(int32_t(in.u32()));
                    a.flags.emplace_back(flag, int16_t(int32_t(in.u32())));
                }
                t.alarms.push_back(std::move(a));
            }
        }
        if (version >= 12) {
            viewedItem_ = int16_t(in.s32());
            viewReturn_.scene = uint16_t(in.u32());
            viewReturn_.frame = uint16_t(in.u32());
            viewReturn_.verticalOffset = uint16_t(in.u32());
        }
        if (version >= 13) {
            const uint32_t phoneState = in.u32();
            phone_.setBatteryLow((phoneState & 1u) != 0);
            phone_.setNoSignal((phoneState & 2u) != 0);
            std::vector<Phone::Picture> pictures(count(100));
            for (Phone::Picture& pic : pictures) {
                pic.sent = in.u32() != 0;
                pic.subjects.resize(count(1000));
                for (int16_t& s : pic.subjects) s = int16_t(in.s32());
                const int32_t w = int32_t(count(4096)), h = int32_t(count(4096));
                auto image = std::make_shared<Surface>(w, h);
                for (uint32_t& pixel : image->pixels) pixel = in.u32();
                pic.image = image;
            }
            phone_.setPictures(std::move(pictures));
        }
        player_ = 0;
        characters_.assign(boot_.players.size(), CharacterStore{});
        std::vector<CharacterNotebook> notebooks;
        if (version >= 14) {
            player_ = uint8_t(count(255));
            characters_.resize(count(255));
            for (CharacterStore& c : characters_) {
                const uint32_t marks = in.u32();
                c.kept = (marks & 1) != 0;
                c.played = (marks & 4) != 0 ? (marks & 2) != 0 : c.kept;
                c.held = int16_t(in.s32());
                c.items.resize(count(1 << 16));
                for (size_t i = 0; i < c.items.size(); ++i) c.items[i] = in.u8() != 0;
                c.order.resize(count(1 << 16));
                for (int16_t& item : c.order) item = int16_t(in.s32());
                c.resources.resize(count(1 << 12));
                for (double& v : c.resources) {
                    uint64_t bits = in.u32();
                    bits |= uint64_t(in.u32()) << 32;
                    std::memcpy(&v, &bits, 8);
                }
                // (The character's own notebook, when written: see the save.)
                const auto word = [&] {
                    std::string s(count(1 << 12), '\0');
                    for (char& ch : s) ch = char(in.u8());
                    return s;
                };
                CharacterNotebook notebook;
                if ((marks & 8) != 0) {
                    for (size_t lists = count(64); lists > 0; --lists) {
                        std::vector<ListEntry>& entries = notebook.lists[uint16_t(in.u32())];
                        entries.resize(count(1 << 14));
                        for (ListEntry& e : entries) {
                            e.key = word();
                            e.mark = uint16_t(in.u32());
                            e.flag = int16_t(in.s32());
                        }
                    }
                    for (size_t n = count(1 << 12); n > 0; --n) notebook.ticked.insert(word());
                    for (size_t n = count(1 << 16); n > 0; --n) notebook.known.push_back(word());
                }
                notebooks.push_back(std::move(notebook));
            }
            // (the one played, whatever the save)
            if (player_ < characters_.size()) characters_[player_].played = true;
            // (Game 16: a load sets the "one played" flags again, as a switch does; see
            // Engine::setPlayedFlags.)
            if (has(Feature::playedFlagsAtLoad)) setPlayedFlags(player_);
            // (The bar is the character's; the phones of the others are as the game starts them.)
            if (player_ < bars_.size()) {
                boot_.buttons = bars_[player_];
                boot_.frameImage = barFrames_[player_];
                if (player_ < textBoxes_.size()) std::tie(boot_.conversationBox, boot_.captionBox) = textBoxes_[player_];
                if (!boot_.frameImage.empty() && resources_.has(boot_.frameImage)) frame_ = resources_.image(boot_.frameImage);
            }
            applyCharacterLook(player_);  // (game 15: the character's own boot chunks; see applyCharacterLook)
            // Fix the active phone's layout to match the restored player: phone_ has the correct
            // runtime state from the save above, but its UI layout comes from start() (player 0).
            // Apply the restored player's look from startPhones_, keeping the runtime state.
            if (player_ < startPhones_.size()) {
                Phone fresh = startPhones_[player_];
                fresh.takeStateFrom(phone_);
                phone_ = std::move(fresh);
            }
            keptText_.clear();
            const size_t texts = count(1 << 16);
            for (size_t i = 0; i < texts; ++i) {
                std::string name = getString();
                keptText_[name] = getString();
            }
        }
        // (Game 15: each character's notebook, the one played's lists its own; its ticks and entries seen are read
        // above. A save without them keeps none for the others, and the one played's lists are made again as the
        // notebook opens.)
        if (has(Feature::notebookPerCharacter)) {
            characterNotebooks_ = std::move(notebooks);
            characterNotebooks_.resize(std::max(characterNotebooks_.size(), boot_.players.size()));
            tasksAside_.reset();
            lists_ = player_ < characterNotebooks_.size() ? characterNotebooks_[player_].lists : decltype(lists_){};
        }
        namedScenes_.clear();
        streams_.clear();
        mainWatches_.clear();
        if (version >= 15) {
            const size_t named = count(1 << 16);
            for (size_t i = 0; i < named; ++i) {
                const uint16_t number = uint16_t(in.u32());
                namedScenes_[number] = getString();
            }
            streams_.resize(count(1 << 12));
            for (SideStream& st : streams_) {
                st.name = getString();
                st.main.scene = uint16_t(in.u32());
                st.main.frame = uint16_t(in.u32());
                st.main.verticalOffset = uint16_t(in.u32());
            }
            mainWatches_.resize(count(1024));
            for (auto& [flag, value] : mainWatches_) {
                flag = int16_t(int32_t(in.u32()));
                value = uint8_t(in.u32());
            }
        }
        collections_.clear();
        collectionsOfScene_.clear();
        if (version >= 16) {
            const size_t kept = count(1 << 16);
            for (size_t i = 0; i < kept; ++i) {
                const std::string name = getString();
                Collection& c = collections_[name];
                c.kind = uint8_t(in.u32());
                c.most = in.u32();
                c.items.resize(count(1 << 20));
                for (std::string& item : c.items) item = getString();
            }
            const size_t bound = count(1 << 16);
            for (size_t i = 0; i < bound; ++i) collectionsOfScene_.insert(getString());
        }
    }
    std::vector<std::pair<int32_t, bool>> savedPanels;  // (each panel's showing count and input, as saved)
    if (version >= 17) {
        // Restore the random states so records replay identically.
        const auto getRng = [&]() {
            const size_t len = count(1 << 20);
            std::string s(len, '\0');
            for (char& c : s) c = char(in.u8());
            return s;
        };
        { std::istringstream ss(getRng()); ss >> random_; }
        { std::istringstream ss(getRng()); ss >> musicRandom_; }
        // Panels display state: games 17 and 18 put back each panel's showing and input;
        // the rest is re-produced by the records from the game's state.
        const size_t pn = count(100);
        for (size_t pi = 0; pi < pn; ++pi) {
            const int32_t shown = int32_t(in.u32());
            const bool input = in.u32() != 0;
            in.u32();  // scrolled
            savedPanels.emplace_back(shown, input);
            const size_t cn = count(1000);
            // visible, enabled, checked, value
            for (size_t ci = 0; ci < cn; ++ci) { in.u32(); in.u32(); in.u32(); in.u32(); }
        }
        { const size_t fl = count(1 << 10); for (size_t i = 0; i < fl; ++i) in.u8(); }  // focus string
        // Record states: held and applied in loadScene after fresh records are created.
        pendingRecordStates_.clear();
        pendingRecordKeys_.clear();
        const size_t rn = count(10000);
        for (size_t ri = 0; ri < rn; ++ri) {
            if (version >= 31) pendingRecordKeys_.push_back(in.u32());
            const size_t rl = count(1 << 20);
            Bytes rs(rl);
            for (uint8_t& b : rs) b = in.u8();
            pendingRecordStates_.push_back(std::move(rs));
        }
    }
    // (Version 18: launcher record for each side stream. Read after all other data so an older
    // save (missing this) simply leaves launchers at kNoRecord and the recovery does not fire.)
    if (version >= 18) {
        for (SideStream& st : streams_) {
            st.launcher = in.u32();
        }
    }
    struct SavedParallelStream {
        bool main = false;
        std::string name, parent;
        int32_t depth = 0;
        bool blocks = false;
        uint8_t mode = 0;
        bool reloadsParent = false;
        SceneChange at;
    };
    std::vector<SavedParallelStream> savedParallelStreams;
    if (version >= 19) {
        auto word = [&]() {
            const size_t length = in.u32();
            if (length > (1u << 10)) throw Error("This saved game is damaged.");
            std::string text;
            for (size_t ch = 0; ch < length; ++ch) text.push_back(char(in.u8()));
            return text;
        };
        const uint32_t streams = in.u32();
        if (streams > 256) throw Error("This saved game is damaged.");
        for (uint32_t i = 0; i < streams; ++i) {
            SavedParallelStream s;
            s.main = in.u32() != 0;
            s.name = word();
            s.parent = word();
            s.depth = int32_t(in.u32());
            s.blocks = in.u32() != 0;
            const uint32_t mode = in.u32();
            s.mode = uint8_t(mode);
            s.reloadsParent = (mode & 0x100u) != 0;
            s.at.scene = uint16_t(in.u32());
            s.at.frame = uint16_t(in.u32());
            savedParallelStreams.push_back(std::move(s));
        }
    }
    if (version >= 20) {
        const uint32_t entries = in.u32();
        if (entries > (1u << 12)) throw Error("This saved game is damaged.");
        for (uint32_t i = 0; i < entries; ++i) {
            const uint16_t word = uint16_t(in.u32());
            const int16_t flag = int16_t(in.u32());
            const int16_t value = int16_t(in.u32());
            if (i < contacts.size()) {
                contacts[i].sceneWord = word;
                contacts[i].flag = flag;
                contacts[i].value = value;
            }
        }
        dayCount_ = int32_t(in.u32());
        const auto text = [&]() {
            const size_t length = in.u32();
            if (length > (1u << 12)) throw Error("This saved game is damaged.");
            std::string s;
            for (size_t ch = 0; ch < length; ++ch) s.push_back(char(in.u8()));
            return s;
        };
        const uint32_t phones = in.u32();
        if (phones > 256) throw Error("This saved game is damaged.");
        for (uint32_t i = 0; i < phones; ++i) {
            if (in.u32() == 0) continue;
            std::vector<Phone::Contact> list(in.u32());
            if (list.size() > (1u << 12)) throw Error("This saved game is damaged.");
            for (Phone::Contact& c : list) {
                for (uint8_t& d : c.digits) d = in.u8();
                c.scene = uint16_t(in.u32());
                c.tag = uint16_t(in.u32());
                c.name = text();
                c.sceneWord = uint16_t(in.u32());
                c.flag = int16_t(in.u32());
                c.value = int16_t(in.u32());
            }
            std::vector<std::string> links(in.u32());
            if (links.size() > (1u << 12)) throw Error("This saved game is damaged.");
            std::vector<int32_t> pages;
            std::vector<int16_t> flags;
            for (std::string& key : links) {
                key = text();
                pages.push_back(int32_t(in.u32()));
                flags.push_back(int16_t(in.u32()));
            }
            std::vector<Phone::Mail> mail(in.u32());
            if (mail.size() > (1u << 12)) throw Error("This saved game is damaged.");
            for (Phone::Mail& m : mail) {
                m.heading = text();
                m.body = text();
                m.flag = int16_t(in.u32());
            }
            const uint8_t news = uint8_t(in.u32());
            if (i >= phones_.size() || i == player_) continue;
            phones_[i].setContacts(std::move(list));
            phones_[i].setOnline(std::move(links), std::move(mail));
            phones_[i].setLinkInfo(std::move(pages), std::move(flags));
            phones_[i].setNews(news);
        }
        const uint32_t lists = in.u32();
        if (lists > (1u << 12)) throw Error("This saved game is damaged.");
        for (uint32_t i = 0; i < lists; ++i) {
            const std::string name = text();
            std::vector<std::string> list(in.u32());
            if (list.size() > (1u << 12)) throw Error("This saved game is damaged.");
            for (std::string& film : list) film = text();
            filmLists_[name] = std::move(list);
        }
        const uint32_t written = in.u32();
        if (written > (1u << 16)) throw Error("This saved game is damaged.");
        writtenValues_.clear();
        for (uint32_t i = 0; i < written; ++i) writtenValues_.insert(size_t(in.u32()));
        enterBoundValues();  // (game 16: the table's binding re-send after its load)
        std::vector<std::pair<std::string, std::string>> journal(in.u32());
        if (journal.size() > (1u << 12)) throw Error("This saved game is damaged.");
        for (auto& [page, entry] : journal) {
            page = text();
            entry = text();
        }
        std::vector<std::pair<std::string, int16_t>> tasks(in.u32());
        if (tasks.size() > (1u << 12)) throw Error("This saved game is damaged.");
        for (auto& [key, flag] : tasks) {
            key = text();
            flag = int16_t(in.u32());
        }
        if (has(Feature::panelNotebook) && panels_.loaded()) {
            clearLists();
            for (const auto& [page, entry] : journal) addJournalEntry(page, entry);
            for (const auto& [key, flag] : tasks) addTaskEntry(key, flag);
        }
    } else if (has(Feature::dayCount) && boot_.endOfDayFlag != kNoFlag) {
        // (An older save: the count of days is taken to be the day value, which it last wrote.)
        const double day = values_[boot_.dayValue];
        dayCount_ = day == kNoValue ? 0 : int32_t(day);
    }
    // (Games 1 to 15: the saved scene is entered with its own continue-sound word; an older save
    // enters it with 0. Game 1's load copies the scene block that ends with the word.)
    if (version >= 21) {
        const bool continueSound = in.u32() != 0;
        if (has(Feature::savedContinueSound)) {
            here.continueSound = continueSound;
        }
    }
    if (version >= 22) {
        for (ScoreRow& row : matchScores_) {
            const size_t length = in.u32();
            if (length > (1u << 12)) throw Error("This saved game is damaged.");
            row.first.clear();
            for (size_t ch = 0; ch < length; ++ch) row.first.push_back(char(in.u8()));
            row.second = int32_t(in.u32());
        }
    }
    remarkSounds_.clear();
    if (version >= 23) {
        const uint32_t n = in.u32();
        if (n > (1u << 16)) throw Error("This saved game is damaged.");
        for (uint32_t i = 0; i < n; ++i) {
            const int16_t key = int16_t(int32_t(in.u32()));
            RemarkSound& sound = remarkSounds_[key];
            sound.channel = uint16_t(in.u32());
            sound.loops = in.u32();
            sound.volume = uint16_t(in.u32());
            sound.pan = int16_t(int32_t(in.u32()));
        }
    }
    if (version >= 24) {
        const uint32_t n = in.u32();
        if (n > (1u << 16)) throw Error("This saved game is damaged.");
        std::vector<bool> opened;
        for (uint32_t i = 0; i < n; ++i) opened.push_back(in.u32() != 0);
        phone_.setMailOpened(opened);
    }
    replyMarks_.fill(replyMarkOff());
    replyMarkMs_.fill(0);
    if (version >= 25) {
        for (size_t k = 0; k < replyMarks_.size(); ++k) {
            replyMarks_[k] = uint8_t(in.u32());
            replyMarkMs_[k] = in.u32();
        }
    }
    filmWindow_.restoredStartTop = -1;
    if (version >= 26) {
        const int32_t startTop = int32_t(in.u32());
        if (has(Feature::windowTopSaved)) filmWindow_.restoredStartTop = std::max(startTop, 0);
    }
    if (version >= 27) {
        const uint32_t indexes = in.u32();
        const bool apply = in.u32() != 0;
        if (has(Feature::scenePalettes)) {
            paletteIndex_ = uint16_t(indexes & 0xffff);
            nextPaletteIndex_ = uint16_t(indexes >> 16);
            appliesPalette_ = apply;
        }
    }
    restoredSceneTime_ = -1;
    if (version >= 28) {
        const uint32_t sceneTime = in.u32();
        if (has(Feature::sceneTimeSaved)) restoredSceneTime_ = sceneTime;
    }
    // (Version 29, game 15: the load takes the saved look of the character played and puts
    // back every character's look with the saved block. An older save leaves the looks as they are.)
    if (version >= 29) {
        std::vector<std::string> looks(count(255));
        for (std::string& look : looks) {
            const size_t length = count(1 << 10);
            for (size_t ch = 0; ch < length; ++ch) look.push_back(char(in.u8()));
        }
        for (size_t c = 0; c < boot_.players.size() && has(Feature::looksPerCharacter); ++c) {
            const std::string& def = boot_.players[c].defaultLook;
            const std::string want = c < looks.size() && !looks[c].empty() ? looks[c] : def;
            const std::string now = c < chosenLooks_.size() && !chosenLooks_[c].empty() ? chosenLooks_[c] : def;
            if (lowerAscii(want) != lowerAscii(now)) takeLook(uint8_t(c), want);
        }
        if (has(Feature::looksPerCharacter)) {
            chosenLooks_ = looks;
            chosenLooks_.resize(boot_.players.size());
        }
    }
    // (Version 30: the notebook's lists. Games 8 and 10 (listsInSave) take them back; an older save leaves them empty,
    // as nothing else in these games makes them again.)
    std::map<uint16_t, std::vector<ListEntry>> savedLists;
    if (version >= 30) {
        for (size_t lists = count(64); lists > 0; --lists) {
            std::vector<ListEntry>& entries = savedLists[uint16_t(in.u32())];
            entries.resize(count(1 << 14));
            for (ListEntry& e : entries) {
                const size_t length = count(1 << 10);
                for (size_t ch = 0; ch < length; ++ch) e.key.push_back(char(in.u8()));
                e.mark = uint16_t(in.u32());
                e.flag = int16_t(in.s32());
            }
        }
    }
    if (has(Feature::listsInSave)) lists_ = std::move(savedLists);
    if (version >= 4) phone_.setContacts(std::move(contacts));
    else phone_.resetContacts();  // an older save: the numbers the game starts with
    // (Games 17 and 18, with their interface libraries: the saved game's interface part holds, for
    // each panel whose state differs from the one its data gives it (shown, shown without input, hidden), the actions
    // that bring it there: from shown, input off (9) if it takes none and hide (2) if hidden; from shown without input,
    // input on (8) if it takes input and hide (2) if hidden; from hidden, show (1) if shown and input off (9) if it
    // takes none. The load takes each of those actions on the panel, after the look's switch has
    // made the look's panels anew.
    // Here every panel is first put back as it stood once read, as a change of look leaves them in the original: the
    // interface reset, every panel gone, and the look's files read anew, so none stands outside them.)
    if (has(Feature::panelsKeptAsRead) && !panelsAsRead_.empty()) {
        panels_.putBack(panelsAsRead_);
        // (No journal or task list entry stands then either: the journal and task list scenes' streams, made anew
        // below, add them again.)
        clearLists();
        std::vector<ndui::Panel>& now = panels_.all();
        if (savedPanels.size() == now.size()) {
            std::vector<std::pair<std::string, uint32_t>> actions;
            for (size_t i = 0; i < now.size(); ++i) {
                const bool shown = savedPanels[i].first > 0, input = savedPanels[i].second;
                const std::string& name = now[i].name();
                const uint32_t mode = now[i].mode;
                if (mode == 0 || mode == 1) {
                    if (mode == 0 && !input) actions.emplace_back(name, ndui::kDisable);
                    if (mode == 1 && input) actions.emplace_back(name, ndui::kEnable);
                    if (!shown) actions.emplace_back(name, ndui::kHide);
                } else if (mode == 2) {
                    if (shown) actions.emplace_back(name, ndui::kShow);
                    if (!input) actions.emplace_back(name, ndui::kDisable);
                }
            }
            for (const auto& [name, type] : actions) {
                ndui::Action a;
                a.type = type;
                a.victim = name;
                panels_.act(a, "");
            }
        }
    }
    if (has(Feature::phoneBookPanel)) showPhoneBook();
    // (Game 16: the stack of pushed scenes is no part of a saved game, and a load leaves it as it
    // stands (see Engine::pushScene); the pushed scene saved is left unused there.)
    if (!has(Feature::sceneStack)) pushedScene_ = pushed;
    // Entering the scene again counts it once more; undo that so counts stay as saved.
    if (sceneCounts_[here.scene] > 0) --sceneCounts_[here.scene];
    loading_ = false;
    // (Games 17 and 18: the original keeps the streams in a saved game (the stream
    // manager is one of its saved parts), and a load makes them anew; the main stream's first scene then enters its
    // part of the world from none, so no part is left, and the part's enter stream begins again only if it was not
    // among the saved ones (beginParallelStream skips a name already running). Game 17's stream manager is game 18's.)
    environment_.clear();
    waitingChannel_ = -1;
    if (streamsSideBySide()) {
        // (As the original's load: every stream made anew in the order saved, each reading its scene afresh.)
        parallelStreams_.clear();
        for (const SavedParallelStream& k : savedParallelStreams) {
            auto s = std::make_unique<ParallelStream>();
            s->main = k.main;
            s->name = k.name;
            s->parent = k.parent;
            s->depth = k.depth;
            s->blocks = k.blocks;
            s->mode = k.mode;
            s->reloadsParent = k.reloadsParent;
            if (!k.main) {
                s->next = k.at;
                s->loading = true;
            }
            parallelStreams_.push_back(std::move(s));
        }
        if (!mainStreamEntry()) resetParallelStreams();
        streamIn_ = nullptr;
        drawDepth_ = 0;
        // (Games 17 and 18: the load tears every stream down, then takes the saved parts in the
        // order they were made known to it: the stream manager, the player's look, the values, the timers (all made
        // as the game starts), then the interface (made known at the first look's load). The look's part clears the
        // look last taken on and switches to the saved one, leaving none: the look loaded, and its OnBecome stream
        // begun as a switch begins it, unless the stream manager's part has already made it again; so the next new game
        // leaves that look.)
        switchLookScenes(0xFF, player_);
    }
    changeScene(here);
}

}  // namespace krol::game
