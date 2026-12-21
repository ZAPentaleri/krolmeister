// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── the notebook's lists ────────────────────────────────────────────────

// A notebook list's entry added (games 8 and 9, types 71): the list, the entry's key and its mark; game 9's has a
// flag after the mark when the mark is 10 or more. Game 8's has none.
// Game 8's delete (72) and mark (73), in the same 37 bytes: the delete takes out the first
// entry whose key matches, the ones after it moving up, and the mark gives every entry whose key matches the record's
// mark; no match does nothing. Each is then done.
class ListEntryEdit : public Record {
public:
    enum Op { kAdd, kDelete, kMark };
    explicit ListEntryEdit(bool v9, Op op = kAdd) : flagAfterMark_(v9), op_(op) {}
    void read(In& in) override {
        list_ = in.u16();
        key_ = in.name();
        mark_ = in.u16();
        if (flagAfterMark_ && mark_ >= 10) flag_ = in.s16();
    }
    void execute(Engine& e) override {
        if (op_ == kDelete) e.deleteListEntry(list_, key_);
        else if (op_ == kMark) e.markListEntries(list_, key_, mark_);
        else e.addListEntry(list_, key_, mark_, flag_);
        done = true;
    }

private:
    bool flagAfterMark_;
    Op op_;
    uint16_t list_ = 0, mark_ = 0;
    int16_t flag_ = kNoFlag;
    std::string key_;
};

// Adds an entry to the notebook's journal or its list of tasks.
// Game 16's (as in the original), in its look's prep files: a journal entry names its
// page and itself; a task names itself and the flag that lets it be ticked off. (Told apart by their lengths.)
class ListEntryAdd : public Record {
public:
    void read(In& in) override {
        list_ = in.u16();
        key_ = in.name();
        mark_ = in.u16();
        flag_ = in.s16();
    }
    void readWith(In& in, Engine& e) override {
        if (!e.has(Feature::journalEntryNamesPage)) {
            read(in);
            return;
        }
        journalOrTask_ = true;
        journal_ = in.remaining() >= 66;
        if (journal_) page_ = in.name();
        key_ = in.name();
        if (!journal_) flag_ = in.s16();
        // (Games 16 and 17: the entry's first name (the page, or the task), when given, must
        // be a key of the game's text tables, else the loader's warning with the name, always (16: the journal
        // loader's module for both lists; 17: each list's own); the record is kept all the same.)
        const std::string& first = journal_ ? page_ : key_;
        if (const WarningsForm game = in.warningsGame(); game != WarningsForm::none && !first.empty() && !e.hasText(first)) {
            in.warn("reference_missing", journal_ || game == WarningsForm::journalModuleForBoth ? "journal_module" : "tasklist_module", {}, {first});
        }
    }
    void execute(Engine& e) override {
        if (journalOrTask_ && journal_) e.addJournalEntry(page_, key_);
        else if (journalOrTask_) e.addTaskEntry(key_, flag_);
        else e.addListEntry(list_, key_, mark_, flag_);
        done = true;
    }

private:
    uint16_t list_ = 0, mark_ = 0;
    int16_t flag_ = kNoFlag;
    std::string key_, page_;
    bool journalOrTask_ = false, journal_ = false;
};

}  // namespace

void addNotebookRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"list-entry:add/index-table", made<ListEntryEdit, false>},
        {"list-entry:add:flag-after-mark/index-table", made<ListEntryEdit, true>},
        {"list-entry:delete/index-table", made<ListEntryEdit, false, ListEntryEdit::kDelete>},
        {"list-entry:mark/index-table", made<ListEntryEdit, false, ListEntryEdit::kMark>},
        {"list-entry:add", made<ListEntryAdd>},
    });
}

}  // namespace krol::game
