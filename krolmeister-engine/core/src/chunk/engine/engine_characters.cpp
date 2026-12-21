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

// ── player characters, their looks, and environments ─────────────────────

void Engine::changePlayerCharacter(uint8_t character) {
    // (Games 15, 16 and 17: a switch to the one played does nothing, its flags left as they
    // are; game 17's switch record asks its switch to test for that.)
    if (has(Feature::switchToSelfIgnored) && character == player_) return;
    // (Game 17 writes the flags later, as its next scene begins: see switchLookScenes.)
    if (!has(Feature::playedFlagsAtScene)) setPlayedFlags(character);
    if (character == player_) return;
    // (Game 15: the character taken on has its bar put back to its start: every icon by its
    // ranges, none kept, and nothing new behind it.)
    if (has(Feature::barResetAtSwitch)) {
        for (IconState& icon : icons_) icon = IconState{};
        iconNews_.fill(0);
    }
    if (has(Feature::lookScenesOnStreams)) switchLookScenes(player_, character);
    enterBoundValues();  // (game 16: a look's change loads its interface, whose re-send enters the bound values)
    const auto playedBefore = [&](uint8_t c) {
        return c < characters_.size() && (has(Feature::characterPlayedMark) ? characters_[c].played : characters_[c].kept);
    };
    const bool firstTime = !playedBefore(character);
    // (Game 15: the item in hand goes back into the inventory at the switch.)
    if (has(Feature::handBackAtSwitch) && heldItem_ != -1) {
        const int16_t back = heldItem_;
        heldItem_ = -1;
        if (back >= 0 && size_t(back) < items_.size() && !items_[size_t(back)]) {
            items_[size_t(back)] = true;
            itemOrder_.insert(itemOrder_.begin(), back);  // (first in the row, as every add of game 15's)
        }
    }
    // What the character played now carries is put away.
    CharacterStore& out = storeOf(player_);
    out.items = items_;
    out.order = itemOrder_;
    out.held = heldItem_;
    out.resources = resourceValues_;
    // (Game 15: and the notebook; see characterNotebooks_.)
    if (has(Feature::notebookPerCharacter)) {
        restoreTasks();
        if (characterNotebooks_.size() < characters_.size()) characterNotebooks_.resize(characters_.size());
        characterNotebooks_[player_] = {lists_, tickedTasks_, knownEntries_};
    }
    // The brothers (the second and third characters) work as one: the one played for the first time takes over
    // the other's money, notebook and telephone; not his items. (Game 15: the money, the
    // notebook's whole store, its lists with their ticks, and the phone's store are copied from the brother.)
    CharacterStore& in = storeOf(character);
    const uint8_t brother = character == 1 ? 2 : character == 2 ? 1 : 0xFF;
    const bool handedOver = firstTime && brother != 0xFF && playedBefore(brother);
    if (handedOver) {
        in.resources = brother == player_ ? resourceValues_ : characters_[brother].resources;
        if (has(Feature::notebookPerCharacter) && brother < characterNotebooks_.size()) characterNotebooks_[character] = characterNotebooks_[brother];
    }
    if (has(Feature::notebookPerCharacter) && character < characterNotebooks_.size()) {
        lists_ = characterNotebooks_[character].lists;
        tickedTasks_ = characterNotebooks_[character].ticked;
        knownEntries_ = characterNotebooks_[character].known;
        if (screen_now_ == Screen::Notebook) layOutNotebook();  // (the lines shown are of the lists now kept)
    }
    // (Game 15: the character's own boot file's chunks are taken again (see applyCharacterLook); one
    // played for the first time with no brother to hand over starts with the money of its own file's UIRC.)
    if (has(Feature::looksPerCharacter) && character < characterLooks_.size()) {
        applyCharacterLook(character);
        if (firstTime && !handedOver) {
            in.resources.clear();
            for (const BootData::Resource& r : characterLooks_[character].resources) in.resources.push_back(double(r.start));
        }
    }
    // The phone goes with the character (the brothers share one: the one played first hands it over), and so does
    // the bar.
    if (character < phones_.size() && player_ < phones_.size()) {
        std::swap(phone_, phones_[player_]);
        if (handedOver) {
            phones_[character] = phones_[brother];
        }
        std::swap(phone_, phones_[character]);
    }
    if (character < bars_.size()) {
        boot_.buttons = bars_[character];
        boot_.frameImage = barFrames_[character];
        if (character < textBoxes_.size()) std::tie(boot_.conversationBox, boot_.captionBox) = textBoxes_[character];
        frame_ = !boot_.frameImage.empty() && resources_.has(boot_.frameImage) ? resources_.image(boot_.frameImage) : frame_;
    }
    items_ = in.items;
    if (items_.size() < out.items.size()) items_.resize(out.items.size(), false);
    itemOrder_ = in.order;
    heldItem_ = in.held;
    if (!in.resources.empty()) resourceValues_ = in.resources;
    in.played = true;
    player_ = character;
}

// (Games 17 and 18, in their player switch: the look taken on is loaded first, and its OnBecome
// scene begun on a stream of its own named after it ("<scene>_Stream"), with the default settings (at the head of the
// list) and no parent, only when the look names an OnLeave scene too; then the look left, if any, has its OnBecome
// scene's stream ended and its OnLeave scene begun on a stream of its own the same way. A new game makes the switch
// from the look last taken on, the same look or another: see Engine::start.)
void Engine::switchLookScenes(uint8_t from, uint8_t to) {
    // (Game 17: the look's interface load remakes the inventory's item buttons; see
    // syncInventoryButtons.)
    if (has(Feature::inventoryIndexSync)) invRebuild_ = true;
    std::array<uint8_t, 8> settings{};
    settings[2] = 1;  // (the original's default settings: at the head of the list)
    // (Game 17: the switch reads the look's boot file: one with no PUIH gives the error
    // routine's warning (the missing chunk's words as its module, the chunk's name as its error) and the look's files
    // are not taken; else the switch adds the look's text file to the game's text tables, a key already there kept (so
    // does the switch the game begins with), and loads its interface: the main panel file not found (looked for in the
    // look's own archive, then in the first look's) gives the switch's warning with the character's name, the file's
    // and the archive's. The boot chunk's own reader always answers that it read.)
    bool lookLoaded = false;
    if (has(Feature::lookBootFiles) && to < boot_.players.size() && boot_.players[to].bootFile) {
        const PlayerLook& look = boot_.players[to];
        if (!look.head) {
            programWarning("PUIH", placedText("program-error", "missing_chunk"));
        } else {
            addTexts(look.textFile);
            if (!boot_.panelMain.empty() && !resources_.has(boot_.panelMain)) {
                programWarning(fillForm(placedText("program-error", "player_ui"), {}, {look.character, boot_.panelMain, look.defaultLook}),
                               placedText("program-error", "player_module"));
            }
            panels_.askLoadTexts();
            lookLoaded = true;
        }
    }
    // (Game 18, in its player switch: the look's boot file read, its text file is added to
    // Engine_Autotext's tables as game 17's is, and the look's interface loaded. In both games the interface's load
    // asks each control's text by its name (see ndui::Panels::askLoadTexts): the panels here are read once, so the asks
    // are taken again with the look's texts now in the tables.)
    if (has(Feature::lookTextsAskedAgain) && to < boot_.players.size() && boot_.players[to].bootFile && boot_.players[to].head) {
        addTexts(boot_.players[to].textFile);
        panels_.askLoadTexts();
    }
    if (to < boot_.players.size() && !boot_.players[to].onLeave.empty() && !boot_.players[to].onBecome.empty()) {
        const std::string& scene = boot_.players[to].onBecome;
        beginParallelStream(scene + "_Stream", scene, 0, settings, false);
    }
    if (from < boot_.players.size()) {
        const PlayerLook& left = boot_.players[from];
        endParallelStream(left.onBecome + "_Stream");
        if (!left.onLeave.empty()) beginParallelStream(left.onLeave + "_Stream", left.onLeave, 0, settings, false);
    }
    lookTaken_ = to;
    // (Game 17: a switch whose look loads marks the character taken on, at a new game, a load,
    // a switch record naming another and cheat mode's F5 alike, after its look scenes are begun; as the next scene
    // begins on any stream, the marked one's flags are written: every character's cleared, then its own set (see
    // Engine::loadScene).)
    if (lookLoaded) playedMarkDue_ = true;
}

// (games 17 and 18, as the original's main stream does when its scene is of another part of the world than the last:
// the stream of the old part's coming scene is ended, then the old part's leaving scene and the new part's coming
// scene each begin on a stream of its own, at the head of the list, with no further depth and no parent.)
void Engine::changeEnvironment(const std::string& to) {
    const std::string from = environment_;
    environment_ = to;
    std::array<uint8_t, 8> settings{};
    settings[2] = 1;  // (the original's default settings: at the head of the list)
    const auto old = boot_.environments.find(from);
    // (The streams are named by the part's code as the boot file writes it.)
    const std::string oldCode = old != boot_.environments.end() ? old->second.code : from;
    if (!from.empty()) endParallelStream(oldCode + "_Enter_Stream");
    if (old != boot_.environments.end()) {
        log("leaving part " + from);
        if (!old->second.exitScene.empty()) beginParallelStream(oldCode + "_Leave_Stream", old->second.exitScene, 0, settings, false);
    }
    if (const auto now = boot_.environments.find(to); now != boot_.environments.end()) {
        log("entering part " + to);
        if (!now->second.enterScene.empty()) beginParallelStream(now->second.code + "_Enter_Stream", now->second.enterScene, 0, settings, false);
    } else if (!to.empty()) {
        log("entering part " + to + ", which the boot file does not list");
    }
}

// (Game 15: at every switch of character the game takes ten chunks again from the
// character's own boot file; of those, the inventory pop-up (UIIV), the camera (UICM), the notebook's layout (UINB) and
// the things held with what they start at (UIRC) are kept here per character and put in place at a switch, the same
// as reading them again, the files being unchanged.)
void Engine::applyCharacterLook(uint8_t character) {
    if (character >= characterLooks_.size()) return;
    const CharacterLook& l = characterLooks_[character];
    const bool newPicture = l.inventoryImage != boot_.inventoryImage;
    boot_.inventoryImage = l.inventoryImage;
    boot_.inventorySource = l.inventorySource;
    boot_.inventoryArea = l.inventoryArea;
    boot_.inventorySlots = l.inventorySlots;
    boot_.inventoryAddLast = l.inventoryAddLast;
    if (l.camera.image != boot_.camera.image) cameraPicture_.reset();
    boot_.camera = l.camera;
    boot_.notebook = l.notebook;
    boot_.resources = l.resources;
    if (newPicture) {
        inventoryPicture_.reset();
        if (!boot_.inventoryImage.empty() && resources_.has(boot_.inventoryImage)) inventoryPicture_ = resources_.image(boot_.inventoryImage);
    }
}

void Engine::loadCharacterLooks() {
    startPhones_.clear();
    bars_.clear();
    barFrames_.clear();
    textBoxes_.clear();
    itemSounds_.clear();
    characterLooks_.clear();
    // (Game 15: the first character's look is the one the boot read; the others' from their own boot files, read into
    // the boot's fields and put back (see applyCharacterLook).)
    const auto lookNow = [this] {
        return CharacterLook{boot_.inventoryImage, boot_.inventorySource, boot_.inventoryArea, boot_.inventorySlots, boot_.camera,
                      boot_.notebook, boot_.resources, boot_.inventoryAddLast};
    };
    const CharacterLook firstLook = lookNow();
    for (size_t i = 0; i < boot_.players.size(); ++i) {
        Phone phone = phone_;
        std::vector<BarButton> bar = boot_.buttons;
        std::string frame = boot_.frameImage;
        std::pair<BootData::TextBox, BootData::TextBox> boxes{boot_.conversationBox, boot_.captionBox};
        const std::string file = boot_.players[i].defaultLook + "_BOOT";
        // (Game 15: the PUIV chunk is a name, the channel, a number of four bytes, the volume,
        // a count, then for each entry the item's number, a count of sounds and that many sound names. Its sounds are
        // said when an item is used where nothing takes it (see Engine::handlePointer).)
        ItemSounds sounds;
        if (has(Feature::itemRemarksPerCharacter) && resources_.has(file)) {
            try {
                const std::vector<Chunk> chunks = parseChunks(resources_.data(file));
                if (const Chunk* puiv = findChunk(chunks, "PUIV")) {
                    In in(puiv->data);
                    sounds.name = in.name();
                    sounds.channel = in.u16();
                    sounds.loops = in.u32();
                    sounds.volume = in.u16();
                    const uint16_t count = in.u16();
                    for (uint16_t k = 0; k < count; ++k) {
                        const uint8_t item = in.u8();
                        std::vector<std::string>& names = sounds.sounds[item];
                        const uint16_t many = in.u16();
                        for (uint16_t s = 0; s < many; ++s) names.push_back(in.name());
                    }
                }
            } catch (const Error& ex) {
                log("the item sounds of " + boot_.players[i].name + " could not be read: " + ex.what());
            }
        }
        itemSounds_.push_back(std::move(sounds));
        if (has(Feature::looksPerCharacter)) {
            CharacterLook look = firstLook;
            if (i > 0 && resources_.has(file)) {
                try {
                    const std::vector<Chunk> chunks = parseChunks(resources_.data(file));
                    readInventoryPopup(findChunk(chunks, "UIIV"));
                    readCamera(findChunk(chunks, "UICM"));
                    readResources(findChunk(chunks, "UIRC"));
                    loadNotebook(chunks);
                    look = lookNow();
                } catch (const Error& ex) {
                    log("the boot chunks of " + boot_.players[i].name + " could not be read: " + ex.what());
                }
                boot_.inventoryImage = firstLook.inventoryImage;
                boot_.inventorySource = firstLook.inventorySource;
                boot_.inventoryArea = firstLook.inventoryArea;
                boot_.inventorySlots = firstLook.inventorySlots;
                boot_.inventoryAddLast = firstLook.inventoryAddLast;
                boot_.camera = firstLook.camera;
                boot_.notebook = firstLook.notebook;
                boot_.resources = firstLook.resources;
            }
            characterLooks_.push_back(std::move(look));
        }
        if (i > 0 && resources_.has(file)) {
            try {
                const std::vector<Chunk> chunks = parseChunks(resources_.data(file));
                if (const Chunk* cell = findChunk(chunks, "UICL")) {
                    if (!phone.loadCameraPhone(cell->data, boot_.viewport)) log("the phone of " + boot_.players[i].name + " is of a form not built");
                }
                if (const Chunk* web = findChunk(chunks, "UIBW")) phone.loadPages(web->data);
                if (const Chunk* task = findChunk(chunks, "TASK")) {
                    Rect caption;
                    readBar(task->data, frame, caption, bar);
                }
                readTextBox(findChunk(chunks, "UICO"), boxes.first);
                readTextBox(findChunk(chunks, "SCTB"), boxes.second);
            } catch (const Error& ex) {
                log("the look of " + boot_.players[i].name + " could not be read: " + ex.what());
            }
        }
        std::string ids;
        for (const BarButton& b : bar) ids += " " + std::to_string(b.id) + ":" + b.image;
        log("bar of " + boot_.players[i].name + ":" + ids);
        startPhones_.push_back(std::move(phone));
        bars_.push_back(std::move(bar));
        barFrames_.push_back(std::move(frame));
        textBoxes_.push_back(std::move(boxes));
    }
}

// ── game 15: the look page ─────────────────────────────────────────────────

// (Game 15: the page lists the archives whose names hold the character's interface name, as the
// archives' folder gives them, each with the title and the swatch its boot file's PUIH names; the row of the
// character's look now stands chosen.)
void Engine::openLookPage() {
    lookRows_.clear();
    lookRowChosen_ = -1;
    lookButtons_ = {{0, 0}};
    lookPressed_ = -1;
    lookPressLeftMs_ = 0;
    // (Game 15: the page lists the first character's looks and sets that character's look,
    // whoever is played.)
    if (boot_.players.empty()) return;
    const std::string prefix = lowerAscii(boot_.players[0].name);
    std::vector<std::string> names = resources_.names();
    std::sort(names.begin(), names.end());
    for (const std::string& name : names) {
        if (name.size() <= 5 || name.compare(name.size() - 5, 5, "_boot") != 0 || name.find(prefix) == std::string::npos) continue;
        try {
            const std::vector<Chunk> chunks = parseChunks(resources_.data(name));
            const Chunk* head = findChunk(chunks, "PUIH");
            if (!head || head->data.size() < 1 + 2 * 33) continue;
            In h(head->data);
            h.skip(1);
            LookRow row;
            row.file = name.substr(0, name.size() - 5);
            row.title = h.name();
            row.swatch = h.name();
            lookRows_.push_back(std::move(row));
        } catch (const Error& ex) {
            log("the look " + name + " could not be read: " + ex.what());
        }
        if (lookRows_.size() >= boot_.lookPage.rows.size()) break;
    }
    // (The row chosen at the opening: the last whose look is the character's look now or its default.)
    const std::string now = !chosenLooks_.empty() ? lowerAscii(chosenLooks_[0]) : std::string();
    const std::string first = lowerAscii(boot_.players[0].defaultLook);
    for (size_t i = 0; i < lookRows_.size(); ++i) {
        const std::string file = lowerAscii(lookRows_[i].file);
        if (file == now || file == first) lookRowChosen_ = int(i);
    }
    lookBack_ = Surface{};
    try {
        if (resources_.has(boot_.lookPage.background)) lookBack_ = *resources_.image(boot_.lookPage.background, false);
    } catch (const Error& ex) {
        log("the look page's picture could not be read: " + std::string(ex.what()));
    }
    lookPageOpen_ = true;
}

// (Game 15.) The page: its background over the whole screen; each row's title written on its
// rectangle's bottom row from its left, in the chosen row's font or the others', and its swatch 36 to the right of the
// rectangle and 5 below its bottom; the OK button's pressed or lit look from the overlay (no look of the Cancel
// button's own is drawn). A button under the pointer lights; a click on it plays channel 23's sound and presses it,
// and once the press time is over and that sound has ended, OK takes the chosen row's look, and either button closes
// the page, back to the set-up page. A click on a row's rectangle or its swatch chooses it.
void Engine::tickLookPage(uint32_t deltaMs, bool released) {
    const BootData::LookPage& l = boot_.lookPage;
    // (The titles are written into the page's background after it is put on the screen, so they show from the next
    // frame on, and a row's letters in one font stay under those of the other once its choice changes.)
    if (lookBack_.width > 0) blit(screen_, 0, 0, lookBack_, lookBack_.bounds(), screen_.bounds());
    std::vector<Rect> swatchPlaces(lookRows_.size());
    for (size_t i = 0; i < lookRows_.size(); ++i) {
        const Rect& row = l.rows[i];
        const size_t font = size_t(int(i) == lookRowChosen_ ? l.chosenFont : l.font);
        if (font < fonts_.count() && lookBack_.width > 0) {
            fonts_.draw(lookBack_, font, row.left, row.bottom - 1, lookRows_[i].title, lookBack_.bounds(), true);
        }
        try {
            if (!resources_.has(lookRows_[i].swatch)) continue;
            const std::shared_ptr<const Surface> swatch = resources_.image(lookRows_[i].swatch);
            const int32_t left = row.right - 1 + 36, bottom = row.bottom - 1 + 5;
            swatchPlaces[i] = Rect{left, bottom - swatch->height + 1, left + swatch->width, bottom + 1};
            blit(screen_, left, swatchPlaces[i].top, *swatch, swatch->bounds(), screen_.bounds());
        } catch (const Error& ex) {
            log("a look's swatch could not be read: " + std::string(ex.what()));
        }
    }
    const auto drawOk = [&] {
        const int state = lookButtons_[0];
        if (state == 0 || !resources_.has(l.overlay)) return;
        try {
            const std::shared_ptr<const Surface> overlay = resources_.image(l.overlay);
            blit(screen_, l.place[0].left, l.place[0].top, *overlay, state == 1 ? l.down[0] : l.lit[0], screen_.bounds());
        } catch (const Error& ex) {
            log("the look page's overlay could not be read: " + std::string(ex.what()));
        }
    };
    if (lookPressed_ >= 0) {
        drawOk();
        lookPressLeftMs_ = lookPressLeftMs_ > deltaMs ? lookPressLeftMs_ - deltaMs : 0;
        if (lookPressLeftMs_ > 0 || mixer_.playing(23)) return;
        if (lookPressed_ == 0 && lookRowChosen_ >= 0 && size_t(lookRowChosen_) < lookRows_.size()) {
            takeLook(0, lookRows_[size_t(lookRowChosen_)].file);
        }
        lookPageOpen_ = false;
        lookBack_ = Surface{};
        lookPressed_ = -1;
        return;
    }
    int overButton = -1, overRow = -1;
    for (int b = 0; b < 2; ++b) {
        if (lookButtons_[size_t(b)] == 1) continue;
        const bool over = l.place[size_t(b)].contains(pointerX_, pointerY_);
        lookButtons_[size_t(b)] = over ? 2 : 0;
        if (over) overButton = b;
    }
    for (size_t i = 0; i < lookRows_.size(); ++i) {
        if (l.rows[i].contains(pointerX_, pointerY_) || swatchPlaces[i].contains(pointerX_, pointerY_)) overRow = int(i);
    }
    pointerOver_ = pointerOver_ || overButton >= 0 || overRow >= 0;
    if (released) {
        if (overButton >= 0) {
            replayChannel(23);
            lookButtons_[size_t(overButton)] = 1;
            lookPressed_ = overButton;
            lookPressLeftMs_ = l.pressMs;
        } else if (overRow >= 0) {
            lookRowChosen_ = overRow;
        }
    }
    drawOk();
}

// (Game 15: a look taken loads its archive's boot file, whose conversation and caption boxes,
// bar, money and inventory replace the character's; the other chunks are the same in every look the game ships.)
void Engine::takeLook(uint8_t character, const std::string& look) {
    if (character >= boot_.players.size()) return;
    if (chosenLooks_.size() < boot_.players.size()) chosenLooks_.resize(boot_.players.size());
    const std::string file = look + "_BOOT";
    if (!resources_.has(file)) return;
    std::vector<Chunk> chunks;
    try {
        chunks = parseChunks(resources_.data(file));
    } catch (const Error& ex) {
        log("the look " + look + " could not be read: " + ex.what());
        return;
    }
    chosenLooks_[character] = look;
    // (Read through the boot's fields, as the characters' looks are read at the start, and put back.)
    const CharacterLook kept{boot_.inventoryImage, boot_.inventorySource, boot_.inventoryArea, boot_.inventorySlots, boot_.camera,
                      boot_.notebook, boot_.resources, boot_.inventoryAddLast};
    readInventoryPopup(findChunk(chunks, "UIIV"));
    readResources(findChunk(chunks, "UIRC"));
    const CharacterLook taken{boot_.inventoryImage, boot_.inventorySource, boot_.inventoryArea, boot_.inventorySlots, boot_.camera,
                       boot_.notebook, boot_.resources, boot_.inventoryAddLast};
    boot_.inventoryImage = kept.inventoryImage;
    boot_.inventorySource = kept.inventorySource;
    boot_.inventoryArea = kept.inventoryArea;
    boot_.inventorySlots = kept.inventorySlots;
    boot_.inventoryAddLast = kept.inventoryAddLast;
    boot_.resources = kept.resources;
    if (character < characterLooks_.size()) characterLooks_[character] = taken;
    if (character < bars_.size() && character < barFrames_.size()) {
        if (const Chunk* task = findChunk(chunks, "TASK")) {
            Rect caption;
            bars_[character].clear();
            readBar(task->data, barFrames_[character], caption, bars_[character]);
        }
    }
    if (character < textBoxes_.size()) {
        readTextBox(findChunk(chunks, "UICO"), textBoxes_[character].first);
        readTextBox(findChunk(chunks, "SCTB"), textBoxes_[character].second);
    }
    log("look of " + boot_.players[character].name + ": " + look);
    if (character != player_) return;
    if (character < bars_.size()) {
        boot_.buttons = bars_[character];
        boot_.frameImage = barFrames_[character];
        frame_ = !boot_.frameImage.empty() && resources_.has(boot_.frameImage) ? resources_.image(boot_.frameImage) : frame_;
    }
    if (character < textBoxes_.size()) std::tie(boot_.conversationBox, boot_.captionBox) = textBoxes_[character];
    applyCharacterLook(character);
}

}  // namespace krol::game
