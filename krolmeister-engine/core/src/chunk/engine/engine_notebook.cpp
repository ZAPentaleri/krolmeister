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

namespace krol::game {

// ── the notebook ────────────────────────────────────────────────────────

namespace {

constexpr uint16_t kTaskList = 3, kJournalList = 4;
constexpr uint16_t kCheckbox = 7;  // the mark a task carries: a box the player can check
// The list's area in the boot data is a little wider than the blank paper: the text keeps this far
// inside it on each side (measured against the notebook's picture, where the paper is 9 in from the
// area's left and 2 in from its right).
// The entries follow one another directly, as in the original: the empty line between them is in their own text.
// A mark takes its own width and three pixels more.
constexpr int32_t kEntryGap = 0, kMarkRoom = 19;

}  // namespace

// The notebook's pop-up: its picture and place, then four interface objects (close, scroll
// slider, two tabs), the list's window, the lines said when a task is ticked, and the headings.
void Engine::loadNotebook(const std::vector<Chunk>& chunks) {
    const Chunk* chunk = findChunk(chunks, "UINB");
    if (!chunk) return;
    In in(chunk->data);
    BootData::Notebook& n = boot_.notebook;
    n.image = in.name();
    in.skip(4);  // which kind of pop-up this is
    n.prepScene = in.u16();
    n.source = in.rect();
    in.skip(16);
    n.place = in.rect().moved(boot_.viewport.left, boot_.viewport.top);
    in.skip(16 + 8);
    in.skip(4 * 49 + 4);  // four sounds, unused in the game looked at, and the close button's word (see below)
    // An interface object: two picture names, a number, four looks, its place twice, six numbers.
    auto object = [&](BootData::Notebook::Object& o, bool withSound) {
        in.skip(66 + 4);
        for (Rect& look : o.look) look = in.rect();
        o.place = in.rect();
        o.track = in.rect();
        in.skip(24);
        if (withSound) in.skip(49 + 4);
    };
    object(n.close, true);
    in.seek(554);
    object(n.slider, false);
    in.seek(760);
    object(n.tab[0], true);
    in.seek(1007);
    object(n.tab[1], true);
    in.seek(1197);
    n.click.name = in.name();
    n.click.channel = in.u16();
    in.skip(6);
    n.click.loops = in.u32();
    n.click.volume = in.u16();
    in.skip(2);
    n.window = in.rect();
    // (The later form has two colors here: games 13 to 15, the journal's and the task
    // list's backgrounds, each blue, green and red.)
    n.listColorsRead = false;
    if (chunk->data.size() >= kNotebookSize + 6) {
        for (uint32_t& color : n.listColor) {
            const uint8_t b = in.u8(), g = in.u8(), r = in.u8();
            color = rgb(r, g, b);
        }
        n.listColorsRead = true;
        in.skip(chunk->data.size() - kNotebookSize - 6);
    } else if (chunk->data.size() > kNotebookSize) {
        in.skip(chunk->data.size() - kNotebookSize);
    }
    n.font = in.u16();
    in.skip(2);  // the mark a ticked task takes once the notebook is closed
    // Whether the list of tasks is replaced above the junior level, and by which text (in the games
    // looked at, the senior level's line that says no list is needed).
    n.tasksAboveJunior = in.u16() != 0;
    n.aboveJuniorText = in.name();
    for (std::string& name : n.done) name = in.name();
    for (std::string& name : n.notYet) name = in.name();
    for (Rect& r : n.heading) r = in.rect();
    n.headingPlace = in.rect();
    if (const Chunk* marks = findChunk(chunks, "MARK")) {
        In m(marks->data);
        n.emptyBox = m.rect();
        n.tickedBox = m.rect();
    }
    // (Games 10 to 15: the close button is the pop-up header's, there when the word at
    // 307 is set, its description at 311; each tab an entry of 247 bytes from 752, a word saying it is there, the value
    // it chooses and its description: pop-up buttons, as the inventory's (see readPopupButton). The tabs' values are 1
    // and 2 in games 10 to 12, 0 and 1 in 13 to 15; the first tab there is the one showing as the notebook opens.)
    In h(chunk->data);
    h.seek(307);
    n.closeRead = h.u32() != 0;
    if (n.closeRead) n.closeButton = readPopupButton(chunk->data, 311);
    for (size_t t = 0; t < 2; ++t) {
        h.seek(752 + t * 247);
        n.tabThere[t] = h.s32() != 0;
        const int32_t value = h.s32();
        n.tabButton[t] = readPopupButton(chunk->data, 752 + t * 247 + 8);
        n.tabButton[t].value = value;
    }
}

void Engine::addListEntry(uint16_t list, const std::string& key, uint16_t mark, int16_t flag) {
    std::vector<ListEntry>& entries = lists_[list];
    for (const ListEntry& e : entries) {
        if (e.key == key) return;  // already listed
    }
    entries.push_back({key, mark, flag});
    // Never shown, so nothing new to light the icon for. (Games 10 to 12:
    // the list's add lights the icon for a new task with no test of the level or of the text that replaces the list.)
    if (list == kTaskList && tasksReplaced() && !has(Feature::taskAddAlwaysNews)) return;
    const std::string known = std::to_string(list) + ":" + key;
    if (std::find(knownEntries_.begin(), knownEntries_.end(), known) == knownEntries_.end()) {
        knownEntries_.push_back(known);
        if (knownEntriesFresh_) iconNews_[kNotebookButton] |= list == kJournalList ? 1 : list == kTaskList ? 2 : 0;
    }
}

void Engine::deleteListEntry(uint16_t list, const std::string& key) {
    const auto found = lists_.find(list);
    if (found == lists_.end()) return;
    std::vector<ListEntry>& entries = found->second;
    const auto at = std::find_if(entries.begin(), entries.end(), [&](const ListEntry& e) { return e.key == key; });
    if (at != entries.end()) entries.erase(at);
}

std::vector<std::pair<std::string, uint16_t>> Engine::listEntries(uint16_t list) const {
    std::vector<std::pair<std::string, uint16_t>> out;
    const auto found = lists_.find(list);
    if (found == lists_.end()) return out;
    for (const ListEntry& e : found->second) out.emplace_back(e.key, e.mark);
    return out;
}

std::vector<int16_t> Engine::listEntryWords(uint16_t list) const {
    std::vector<int16_t> out;
    const auto found = lists_.find(list);
    if (found == lists_.end()) return out;
    for (const ListEntry& e : found->second) out.push_back(e.flag);
    return out;
}

void Engine::markListEntries(uint16_t list, const std::string& key, uint16_t mark) {
    const auto found = lists_.find(list);
    if (found == lists_.end()) return;
    for (ListEntry& e : found->second) {
        if (e.key == key) e.mark = mark;
    }
}

// The notebook's lists are made afresh each time it is opened, by the records of a chain of
// scenes kept for the purpose: each adds its entry if the story has reached it. The scenes are
// read through here without being entered; the last holds the record that says the lists are ready.
void Engine::addJournalEntry(const std::string& page, const std::string& entry) {
    // (As in the original: the page's title goes into the journal's list once; the entry is a copy of the journal's
    // entry control, named after it, in the page's own panel, its text added. Game 16: an entry already made is
    // not made again.)
    if (has(Feature::panelNotebook) && std::find(madeEntries_[0].begin(), madeEntries_[0].end(), entry) != madeEntries_[0].end()) return;
    const std::string title = text(page);
    if (!journalPages_.count(title)) {
        journalPages_[title] = page;
        if (ndui::Control* list = panels_.control("JournalItems")) list->items.push_back(title);
    }
    if (!panels_.create(entry, "JournalEntry", page)) {
        log("journal: no entry could be made for " + entry + " on " + page);
        return;
    }
    madeEntries_[0].push_back(entry);
    journalOrder_.emplace_back(page, entry);
    panelCommand(ndui::kScroll, entry, text(entry), 0);
}

void Engine::addTaskEntry(const std::string& key, int16_t flag) {
    // (As in the original: a copy of the task list's entry, a check box named after the task, its text set.)
    if (has(Feature::panelNotebook) && std::find(madeEntries_[1].begin(), madeEntries_[1].end(), key) != madeEntries_[1].end()) return;
    if (!panels_.create(key, "TasklistEntry", "TasklistDialog")) {
        log("task list: no entry could be made for " + key);
        return;
    }
    madeEntries_[1].push_back(key);
    taskFlags_[key] = flag;
    panelCommand(ndui::kSet, key, text(key), 0);
    if (ndui::Control* c = panels_.control(key)) c->checked = keptText_.count("task ticked " + key) != 0;
}

void Engine::clearLists() {
    for (size_t which = 0; which < 2; ++which) {
        for (const std::string& name : madeEntries_[which]) panels_.destroy(name);
        madeEntries_[which].clear();
    }
    journalPages_.clear();
    journalOrder_.clear();
    taskFlags_.clear();
    if (ndui::Control* list = panels_.control("JournalItems")) list->items.clear();
}

void Engine::runLists() {
    if (runningLists_ || !panels_.loaded()) return;
    runningLists_ = true;
    for (size_t which = 0; which < 2; ++which) {
        if (!prepLoaded_[which]) {
            prepLoaded_[which] = true;
            const std::string& file = which == 0 ? boot_.journalPrep : boot_.tasklistPrep;
            Bytes data;
            if (!file.empty()) {
                data = resources_.dataFrom(panelArchive_, file);
                if (data.empty() && resources_.has(file)) data = resources_.data(file);
            }
            try {
                if (!data.empty()) {
                    for (const Chunk& chunk : parseChunks(data)) {
                        if (chunk.tag != "ACT" || chunk.data.size() < 0x32) continue;
                        if (std::unique_ptr<Record> record = loadRecord(chunk.data, *this, &chunk)) prepRecords_[which].push_back(std::move(record));
                    }
                }
            } catch (const Error& ex) {
                log("notebook: " + file + " could not be read: " + ex.what());
            }
        }
        for (const std::unique_ptr<Record>& record : prepRecords_[which]) {
            evaluate(*record, *this, false);
            if (!record->dependencies.satisfied || firstRunRefused(*record)) continue;
            record->done = false;
            record->state = Record::State::Begin;
            record->execute(*this);
            if (record->sizeDropped) record->done = true;  // (run that once: see firstRunRefused)
        }
    }
    runningLists_ = false;
}

void Engine::rebuildList(bool journal) {
    if (has(Feature::panelNotebook)) {
        runLists();  // (kept, not made afresh: see runLists)
        return;
    }
    // (Games 17 and 18 name no file to make the lists from: their entries are made by the records of the character's
    // own journal and task list scenes as the game goes on, and showing a list leaves them as they are.)
    const std::string& file = journal ? boot_.journalPrep : boot_.tasklistPrep;
    if (file.empty()) return;
    const size_t which = journal ? 0 : 1;
    for (const std::string& name : madeEntries_[which]) panels_.destroy(name);
    madeEntries_[which].clear();
    if (journal) {
        journalPages_.clear();
        if (ndui::Control* list = panels_.control("JournalItems")) list->items.clear();
    } else {
        taskFlags_.clear();
    }
    Bytes data = resources_.dataFrom(panelArchive_, file);
    if (data.empty() && resources_.has(file)) data = resources_.data(file);
    if (data.empty()) {
        log("notebook: the prep file " + file + " is not in the package");
        return;
    }
    // Every record of the prep file whose conditions hold adds its entry, in the file's order, each entry once (as
    // game 16 does).
    try {
        for (const Chunk& chunk : parseChunks(data)) {
            if (chunk.tag != "ACT" || chunk.data.size() < 0x32) continue;
            const std::unique_ptr<Record> record = loadRecord(chunk.data, *this, &chunk);
            if (!record) continue;
            evaluate(*record, *this, false);
            if (record->dependencies.satisfied && !firstRunRefused(*record)) record->execute(*this);
        }
    } catch (const Error& ex) {
        log("notebook: " + file + " could not be read: " + ex.what());
    }
}

void Engine::showJournalPage(const std::string& title) {
    // (As in the original: every page is hidden, then the one chosen is shown from its top.)
    const auto found = journalPages_.find(title);
    if (found == journalPages_.end()) {
        KROL_FALLBACK("chunk.notebook.page_unknown", title);
        return;
    }
    for (const auto& entry : journalPages_) {
        if (ndui::Panel* p = panels_.panel(entry.second)) {
            while (p->visible()) panelCommand(ndui::kHide, entry.second, "", 0);
        }
    }
    journalPage_ = found->second;
    if (ndui::Panel* p = panels_.panel(journalPage_)) {
        p->scrolled = 0;
        panels_.relayout(*p);
    }
    panelCommand(ndui::kShow, journalPage_, "", 0);
}

void Engine::tickTask(const std::string& key, bool on) {
    // (As in the original: a tick cannot be taken back; a task is ticked off only once its flag is set, with one
    // sound, or else the box is cleared again with the other.)
    ndui::Control* c = panels_.control(key);
    if (!c) {
        KROL_FALLBACK("chunk.notebook.task_unknown", key);
        return;
    }
    if (!on) {
        c->checked = true;
        return;
    }
    const auto found = taskFlags_.find(key);
    const int16_t flag = found == taskFlags_.end() ? kNoFlag : found->second;
    if (flag != kNoFlag && flag >= 0 && !this->flag(flag, 1)) {
        c->checked = false;
        playPicked(boot_.taskNotYetSound);
        return;
    }
    keptText_["task ticked " + key] = "1";
    playPicked(boot_.taskDoneSound);
}

void Engine::playPicked(const BootData::PickedSound& sound) {
    if (sound.names.empty()) return;
    const std::string& name = sound.names[sound.names.size() == 1 ? 0 : krol::UniformInt<size_t>(0, sound.names.size() - 1)(random_)];
    playSound(name, sound.channel, 1, sound.volume);
    const std::string words = text(name);
    if (!words.empty()) showSpoken(words);
}

void Engine::buildLists(uint16_t scene) {
    // (Game 15: the lists are the character's own and kept; the making only adds to them. A game whose notebook names
    // no scenes to make them from (game 10) keeps the entries its scenes' records added as it was played:
    // opening the notebook leaves them as they are.)
    if (has(Feature::notebookPerCharacter)) restoreTasks();
    else if (scene != kNoScene) lists_.clear();
    listsReady_ = false;
    prepping_ = true;
    for (int hops = 0; hops < 16 && scene != kNoScene && !listsReady_; ++hops) {
        prepNext_ = kNoScene;
        try {
            for (const Chunk& chunk : resources_.chunksWithIncludes("S" + std::to_string(scene))) {
                if (chunk.tag != "ACT" || chunk.data.size() < 0x32) continue;
                const std::string mechanic = mechanicName(chunk.data[0x30]);
                if (mechanic != "list-entry:add" && mechanic != "scene-change" && mechanic != "popup-prep") continue;
                const std::unique_ptr<Record> record = loadRecord(chunk.data, *this, &chunk);
                if (!record) continue;
                evaluate(*record, *this, false);
                if (record->dependencies.satisfied && !firstRunRefused(*record)) record->execute(*this);
                if (listsReady_ || prepNext_ != kNoScene) break;
            }
        } catch (const Error& ex) {
            log("notebook: scene " + std::to_string(scene) + " could not be read: " + ex.what());
            break;
        }
        scene = prepNext_;
    }
    prepping_ = false;
    // Above the junior level the tasks are not listed: the one text the notebook names stands in
    // their place, with no box to tick.
    if (tasksReplaced()) {
        if (has(Feature::notebookPerCharacter)) tasksAside_ = lists_[kTaskList];
        lists_[kTaskList] = {ListEntry{boot_.notebook.aboveJuniorText, 0, kNoFlag}};
    }
}

// (Game 15) The task list put back in place of the text shown for it.
void Engine::restoreTasks() {
    if (!tasksAside_) return;
    lists_[kTaskList] = std::move(*tasksAside_);
    tasksAside_.reset();
}

bool Engine::tasksReplaced() const {
    const BootData::Notebook& n = boot_.notebook;
    return n.tasksAboveJunior && difficulty_ != 0 && !text(n.aboveJuniorText).empty();
}

void Engine::openNotebook() {
    const BootData::Notebook& n = boot_.notebook;
    if (n.image.empty() || !resources_.has(n.image)) {
        log("notebook: the game has none this engine can show");
        return;
    }
    buildLists(n.prepScene);
    knownEntriesFresh_ = true;
    // The game as it stood, to draw the pop-up over.
    behind_ = pointerShown_ && withoutPointer_.width == screen_.width ? withoutPointer_ : screen_;
    screen_now_ = Screen::Notebook;
    screenPicture_ = resources_.image(n.image);
    notebookTab_ = 0;
    notebookClosePressMs_ = -1;
    notebookTabPressMs_ = {-1, -1};
    notebookTickStage_ = 0;
    iconNews_[kNotebookButton] &= uint8_t(~1u);  // the journal is showing
    layOutNotebook();
    log("screen: notebook (" + std::to_string(lists_[kJournalList].size()) + " journal entries, " +
        std::to_string(lists_[kTaskList].size()) + " tasks)");
}

// Sets the showing tab's entries out one under another, the newest first.
void Engine::layOutNotebook() {
    const BootData::Notebook& n = boot_.notebook;
    const bool tasks = notebookTab_ == 1;
    const std::vector<ListEntry>& entries = lists_[tasks ? kTaskList : kJournalList];
    notebookLines_.clear();
    notebookScroll_ = 0;
    const size_t font = std::min<size_t>(n.font, fonts_.count() ? fonts_.count() - 1 : 0);
    // As the original draws text: the text keeps the width of the font's letter "o" from the
    // left edge, and its first line stands twice that far down from the top.
    notebookMargin_ = std::max(fonts_.width(font, "o"), 1);
    int32_t y = std::max(2 * notebookMargin_ - fonts_.letterHeight(font), 0);
    // (Games 10 and 11: the text keeps no distance from the right edge; a mark is drawn in
    // the line where the entry begins and the writing moves on by the mark's width and 3 pixels; a wrapped line starts
    // again at the left margin, under the mark. Game 12: the same, its one margin the
    // width of "o", every new line at the left margin. Games 13 to 15: the same.)
    const bool markMargins = has(Feature::notebookMargins);
    for (size_t i = entries.size(); i-- > 0;) {
        const ListEntry& e = entries[i];
        NotebookLine line;
        line.entry = i;
        line.indent = e.mark != 0 && !markMargins ? kMarkRoom : 0;
        // (Games 12 to 15: the width taken is that of the picture the mark is drawn with,
        // the ticked box or the empty one.)
        const int32_t markWidth = tickedTasks_.count(e.key) != 0 ? n.tickedBox.width() : n.emptyBox.width();
        const int32_t firstIndent = e.mark != 0 && markMargins ? markWidth + 3 : 0;
        const int32_t room = n.window.width() - line.indent - (markMargins ? 1 : 2) * notebookMargin_;
        int32_t used = 0;
        line.text = std::make_shared<const Surface>(fonts_.render(font, text(e.key), room, 1, 0, 0, used, firstIndent));
        line.top = y;
        line.height = std::max(used, fonts_.count() ? fonts_.lineHeight(font) : 12);
        y += line.height + kEntryGap;
        notebookLines_.push_back(line);
    }
    notebookHeight_ = y;
}

// One frame of the notebook: its buttons, the scrolling list, ticking a task.
void Engine::tickNotebook(uint32_t deltaMs) {
    const BootData::Notebook& n = boot_.notebook;
    const bool released = pointerWasDown_ && !pointerDown_;
    const bool pressedNow = pointerDown_ && !pointerWasDown_;
    pointerWasDown_ = pointerDown_;
    rightWasDown_ = rightDown_;
    pointerKind_ = pointerArrow();
    pointerItem_ = -1;
    pointerOver_ = false;

    screen_ = behind_;
    if (!screenPicture_) return;
    blit(screen_, n.place.left, n.place.top, *screenPicture_, n.source, screen_.bounds());
    // (Games 10 to 15: the tabs and the close button are pop-up buttons. A click over
    // one plays its click sound and starts its press time, once; when the time is over and the sound's channel quiet it
    // acts: a tab shows its list (the one showing: nothing more), the close button closes the notebook. A tab is drawn
    // in its lit look under the pointer when its word says so, else its first look when showing and its third when not;
    // the close button in its pressed look until it acts, else its lit look under the pointer when its word says so,
    // else its first. The pointer lights over either when its word says so.)
    const auto draw = [&](const BootData::PopupButton& b, size_t look) {
        if (!b.look[look].empty()) blit(screen_, b.area.left, b.area.top, *screenPicture_, b.look[look], screen_.bounds());
    };
    for (size_t t = 0; t < 2; ++t) {
        const BootData::PopupButton& b = n.tabButton[t];
        if (!n.tabThere[t]) continue;
        const bool over = b.area.contains(pointerX_, pointerY_);
        pointerOver_ = pointerOver_ || (over && b.pointerLook);
        if (over && released) pressPopupButton(b, notebookTabPressMs_[t]);
        if (popupPressOver(b, notebookTabPressMs_[t], deltaMs) && notebookTab_ != int(t)) {
            notebookTab_ = int(t);
            iconNews_[kNotebookButton] &= uint8_t(~(1u << t));
            layOutNotebook();
        }
        draw(b, over && b.hoverLook ? 1 : notebookTab_ == int(t) ? 0 : 2);
    }
    blit(screen_, n.headingPlace.left, n.headingPlace.top, *screenPicture_, n.heading[size_t(notebookTab_)], screen_.bounds());

    // The slider: its knob shows how far down the list is, and goes where the pointer drags it.
    const Rect& track = n.slider.track;
    const int32_t knobH = n.slider.look[0].height();
    const int32_t travel = std::max(track.height() - knobH, 1);
    const int32_t most = std::max(notebookHeight_ - n.window.height(), 0);
    if (pressedNow && track.contains(pointerX_, pointerY_)) sliderHeld_ = 0;
    if (!pointerDown_) sliderHeld_ = -1;
    if (sliderHeld_ == 0 && most > 0) {
        const int32_t along = std::max(0, std::min(pointerY_ - track.top - knobH / 2, travel));
        notebookScroll_ = along * most / travel;
    }
    if (most > 0) {
        pointerOver_ = pointerOver_ || track.contains(pointerX_, pointerY_);
        blit(screen_, track.left, track.top + notebookScroll_ * travel / most, *screenPicture_,
             n.slider.look[sliderHeld_ == 0 ? 2 : 0], screen_.bounds());
    }

    // The list, through its window. (Games 13 to 15: the list's text is written on a
    // surface filled with the list's color, which is put in the window, edges in, without a see-through color: the
    // window shows that color behind the text, not the paper.)
    if (n.listColorsRead) {
        fill(screen_, {n.window.left, n.window.top, n.window.right + 1, n.window.bottom + 1}, n.listColor[notebookTab_ == 1 ? 1 : 0]);
    }
    const std::vector<ListEntry>& entries = lists_[notebookTab_ == 1 ? kTaskList : kJournalList];
    const std::shared_ptr<const Surface> marks =
        !boot_.pointerImage.empty() && resources_.has(boot_.pointerImage) ? resources_.image(boot_.pointerImage) : nullptr;
    for (const NotebookLine& line : notebookLines_) {
        const ListEntry& entry = entries[line.entry];
        const int32_t y = n.window.top + line.top - notebookScroll_;
        if (y + line.height <= n.window.top || y >= n.window.bottom) continue;
        if (line.text) blit(screen_, n.window.left + notebookMargin_ + line.indent, y, *line.text, line.text->bounds(), n.window);
        if (entry.mark == 0) continue;
        const bool checked = tickedTasks_.count(entry.key) != 0;
        if (marks) blit(screen_, n.window.left + notebookMargin_, y, *marks, checked ? n.tickedBox : n.emptyBox, n.window);
        // A click on a task that is not yet ticked: it is ticked if the game counts it done, and
        // either way a line is said.
        const Rect row{n.window.left, std::max(y, n.window.top), n.window.right, std::min(y + line.height, n.window.bottom)};
        if (checked || entry.mark != kCheckbox || !row.contains(pointerX_, pointerY_)) continue;
        pointerOver_ = true;
        if (!released || sliderHeld_ != -1) continue;
        // (Games 10 to 15: a task done is ticked and the close button's click sound
        // heard, and 400 ms later one of the done lines said; a task not done says one of the not-yet lines at once.)
        const bool isDone = entry.flag == kNoFlag || flagNow(entry.flag) != 0;
        if (isDone) {
            tickedTasks_.insert(entry.key);
            const BootData::PopupButton& c = n.closeButton;
            if (!c.sound.empty()) playSound(c.sound, c.channel, 1, c.volume);
            notebookTickStage_ = 1;
            notebookTickMs_ = 400;
        } else {
            notebookTickStage_ = 0;
            sayNotebookLine(n.notYet);
        }
    }
    if (notebookTickStage_ == 1) {
        notebookTickMs_ -= int32_t(deltaMs);
        if (notebookTickMs_ < 0) {
            notebookTickStage_ = 0;
            sayNotebookLine(n.done);
        }
    }

    if (n.closeRead) {
        const BootData::PopupButton& b = n.closeButton;
        const bool over = b.area.contains(pointerX_, pointerY_);
        pointerOver_ = pointerOver_ || (over && b.pointerLook);
        if (over && released) pressPopupButton(b, notebookClosePressMs_);
        draw(b, notebookClosePressMs_ >= 0 ? 2 : over && b.hoverLook ? 1 : 0);
        if (popupPressOver(b, notebookClosePressMs_, deltaMs)) {
            closeNotebook();
            return;
        }
    }
    renderPointer();
}

// (Games 10 to 15) One of a ticked task's three lines, by chance: a line with no name
// or "NO SOUND" is passed over and another drawn, until one with a name comes up or the first is drawn without one,
// when none is said. It is heard on the close button's sound channel, at its volume.
void Engine::sayNotebookLine(const std::array<std::string, 3>& lines) {
    const BootData::PopupButton& c = boot_.notebook.closeButton;
    for (int tries = 0; tries < 64; ++tries) {
        const size_t pick = size_t(random_() % 3);
        const std::string& said = lines[pick];
        if (!said.empty() && lowerAscii(said) != "no sound") {
            playSound(said, c.channel, 1, c.volume);
            showSpoken(text(said));
            return;
        }
        if (pick == 0) return;
    }
}

// The notebook put away: by its close button, or by a record opening another pop-up (controlBarIcon).
void Engine::closeNotebook() {
    restoreTasks();
    screen_now_ = Screen::Game;
    screenPicture_.reset();
    notebookLines_.clear();
    log("screen: game");
}

}  // namespace krol::game
