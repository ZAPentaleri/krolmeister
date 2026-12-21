// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

namespace krol::game {

namespace {

// ── flags and values ────────────────────────────────────────────────────

// Sets flags as soon as it runs: two in the short form, ten in the full one (a label of -1 is no flag).
class EventFlags : public Record {
public:
    explicit EventFlags(bool terse, bool counted = false) : terse_(terse), counted_(counted) {}
    void read(In& in) override {
        // (game 15 writes only the flags it sets, after their number.)
        flags_.resize(counted_ ? in.u16() : terse_ ? 2 : 10);
        for (Flag& f : flags_) {
            f.label = in.s16();
            f.value = uint8_t(in.u16());
        }
    }
    void execute(Engine& e) override {
        for (const Flag& f : flags_) e.setFlag(f);
        done = true;
    }

protected:
    bool terse_, counted_ = false;
    std::vector<Flag> flags_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_flags.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Sets flags when its place is clicked: a place on one or more facings, with a pointer shape in the forms that
// name one.
class EventFlagsHotspot : public EventFlags {
public:
    // (game 16's: counted flags and a pointer shape of four bytes, as in the original.)
    // tableIndex: game 6's table-index setter (67): the table index (+0), the kind (+2: 1 steps
    // up, N going round to 1; 2 down, 1 going round to N), the entry-right flag (+3) and the all-right flag (+5), the
    // ten flags, a word the run never reads (+0x2f), then the places. Clicked: the ten flags set, the value stepped
    // and stored; equal to its right value, the entry-right flag set (never cleared here); the all-right flag cleared,
    // then set when every index 1 to N holds its right value.
    EventFlagsHotspot(bool terse, bool hasCursor, bool wideCursor = false, bool tableIndex = false)
        : EventFlags(terse, wideCursor), hasCursor_(hasCursor), wideCursor_(wideCursor), tableIndex_(tableIndex) {}
    void read(In& in) override {
        if (tableIndex_) {
            index_ = in.u16();
            kind_ = in.u8();
            entryRight_ = in.s16();
            allRight_ = in.s16();
        }
        EventFlags::read(in);
        if (tableIndex_) in.skip(2);
        if (wideCursor_) cursor = uint16_t(in.u32());
        else if (hasCursor_) cursor = in.u16();
        hotspots_ = readHotspots(in);
    }
    bool clickable() const override { return true; }
    void execute(Engine& e) override {
        // (A click on a place whose cursor is one of the puzzle-drag cursors is swallowed (not from game 17, whose
        // cursors 36 and 37 are the turns of a scene's way on: game 17's crossings, 2311, are clicked so): from
        // game 12 on those begin at the open hand, 36; before, one earlier. Game 15's ice cooler is
        // clicked with cursor 35.)
        // (Taken below cursor 35 in game 11, 36 in game 12, 40 in games 13 to 15. In
        // game 16: its event-flags places are made by its scene-change class, whose click tests only that the
        // point is in a place of the current frame; no cursor is compared, so game 16 takes the click whatever its
        // cursor, as game 17.)
        const int limit = e.layout(Layout::flagCursorLimit);
        if (state == State::Trigger && (cursor < limit || e.has(Feature::flagClickAnyCursor))) {
            hasHotspot = false;
            for (const Flag& f : flags_) e.setFlag(f);
            if (tableIndex_ && e.hasPuzzleTable()) stepTable(e);
            finish();
            return;
        }
        state = State::Run;
        pickHotspot(*this, hotspots_, e);
    }

private:
    void stepTable(Engine& e) const {
        const int32_t n = e.puzzleTableCount(), index = int32_t(index_);
        int32_t value = e.puzzleTableValue(index);
        if (kind_ == 1) value = value >= n ? 1 : value + 1;
        else if (kind_ == 2) value = value <= 1 ? n : value - 1;
        e.setPuzzleTableValue(index, value);
        if (value == e.puzzleTableRight(index) && entryRight_ != kNoFlag) e.setFlag(entryRight_, 1);
        if (allRight_ != kNoFlag) e.setFlag(allRight_, e.puzzleTableAllRight() ? 1 : 0);
    }

    bool hasCursor_, wideCursor_;
    bool tableIndex_ = false;
    uint16_t index_ = 0;
    uint8_t kind_ = 0;
    int16_t entryRight_ = kNoFlag, allRight_ = kNoFlag;
    std::vector<Hotspot> hotspots_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_flags.inc).
    void places(std::vector<Place>& out) const override;
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Sets one of the game's kept values, or adds to it (a value never set is taken as the number given), or (mode 2)
// sets it to a number picked at random from the first number given up to, not including, the second.
// Writing the day's value in a game with days sends the player to bed.
class SetValue : public Record {
public:
    void read(In& in) override {
        index_ = in.u8();
        mode_ = in.u8();
        set_ = mode_ != 0;
        value_ = in.s16();
        if (mode_ == 2) upTo_ = in.s16();
    }
    void readWith(In& in, Engine& e) override {
        read(in);
        // (Game 16: some carry more data after this, which the original passes over, and so does this.)
        if (e.has(Feature::trailingDataSkipped)) in.skip(in.remaining());
    }
    void execute(Engine& e) override {
        // (In a game with days, writing the day's value sends the player to bed.)
        if (e.boot().endOfDayFlag != kNoFlag && index_ == e.boot().dayValue) e.askSleep();
        const double current = e.value(index_);
        int16_t value = value_;
        if (mode_ == 2 && upTo_ > value_) value = krol::UniformInt<int16_t>(value_, int16_t(upTo_ - 1))(e.random());
        e.setValue(index_, set_ || current == kNoValue ? value : current + value);
        finish();
    }

private:
    uint8_t index_ = 0, mode_ = 0;
    bool set_ = false;
    int16_t value_ = 0, upTo_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_flags.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Sets a combined value to the sum of up to five parts, each a value of the table at a percentage, or a number
// given outright (the table's "the number itself").
class SetValueCombo : public Record {
public:
    void read(In& in) override {
        index_ = in.u8();
        for (auto& [source, percent] : parts_) {
            source = in.u8();
            percent = in.s16();
        }
    }
    void execute(Engine& e) override {
        if (e.has(Feature::valueSumBySignedIndex)) {
            // (As in the original: a part of 0xFC is none, 0xFD a number given outright; any other names a
            // value by a signed number (0xFF, -1, the day); each value is taken whole, the sum is taken whole, and
            // the value is set only if some part counted.)
            double sum = 0;
            bool any = false;
            for (const auto& [source, percent] : parts_) {
                if (source == 0xFC) continue;
                any = true;
                if (source == 0xFD) sum += percent;
                else sum += std::trunc(e.value(size_t(uint16_t(int16_t(int8_t(source)))))) * percent / 100.0;
            }
            if (any) e.setValue(index_, std::trunc(sum));
            finish();
            return;
        }
        double sum = 0;
        for (const auto& [source, percent] : parts_) {
            if (source == valueTable(e).none) continue;
            if (source == valueTable(e).literal) {
                sum += percent;
            } else if (e.value(source) != kNoValue) {
                sum += e.value(source) * percent / 100.0;
            }
        }
        // (In the games with things to spend only a combined value is set this way, as the original of game 12
        // does: any other number is an error there and nothing is set.)
        const ValueTable table = valueTable(e);
        if (!e.hasResources() || (size_t(index_) >= table.singles && size_t(index_) < table.singles + table.combos)) e.setValue(index_, sum);
        finish();
    }

private:
    uint8_t index_ = 0;
    std::array<std::pair<uint8_t, int16_t>, 10> parts_{};
};

// Tests a kept value against others (every combined one, every single one, five named ones, or numbers given
// outright) and sets a flag if any comparison holds: equal, less, greater, at least, at most.
class ValueTest : public Record {
public:
    void read(In& in) override {
        index_ = in.u8();
        kind_ = in.u8();
        condition_ = in.u8();
        for (uint8_t& i : others_) i = in.u8();
        flag_ = in.s16();
    }
    void execute(Engine& e) override {
        if (e.has(Feature::valueTestBySignedIndex)) {
            // (Game 16, as in the original: each number of a value is signed (-1, 0xFF, the day) and 0xFC is
            // none; kind 1 tests against every other value, 2 against the values named, 3 against the numbers
            // written; the flag is set if any of them holds. Its tests are its own: 0 equal, 1 greater, 2 at least,
            // 3 less, 4 at most, 5 not equal, the value tested on the left.)
            const auto compare = [&](double a, double b) {
                switch (condition_) {
                    case 0: return std::fabs(a - b) <= 0.001;  // (as the original, within a thousandth)
                    case 1: return a > b;
                    case 2: return a >= b;
                    case 3: return a < b;
                    case 4: return a <= b;
                    case 5: return std::fabs(a - b) > 0.001;
                    default: return false;
                }
            };
            const auto valueOf = [&](uint8_t n) { return e.value(size_t(uint16_t(int16_t(int8_t(n))))); };
            // (Game 16: the value tested is cut to a whole number, toward zero.)
            const double tested = e.has(Feature::valueTestedWhole) ? std::trunc(valueOf(index_)) : valueOf(index_);
            bool any = false;
            if (kind_ == 1 && e.has(Feature::valueTestedWhole)) {
                // (Game 16: the test must hold against every value in its table's map, the one
                // tested and those numbered below 0 left out; an empty walk holds. The map holds the values written
                // or read (Engine::writtenValues): the values the records read as they run, and those bound to the
                // panels' controls, which the table's re-send reads (Engine::enterBoundValues).)
                any = true;
                const size_t own = size_t(uint16_t(int16_t(int8_t(index_))));
                for (size_t i : e.writtenValues()) {
                    if (i == own || i >= 0x8000) continue;
                    if (!compare(tested, e.value(i))) {
                        any = false;
                        break;
                    }
                }
            } else if (kind_ == 1) {
                const ValueTable table = valueTable(e);
                for (size_t i = 0; i < table.singles + table.combos && !any; ++i) {
                    if (i != index_) any = compare(tested, e.value(i));
                }
            } else if (kind_ == 2 || kind_ == 3) {
                for (uint8_t o : others_) {
                    if (o == 0xFC || any) continue;
                    any = compare(tested, kind_ == 2 ? valueOf(o) : double(int8_t(o)));
                }
            } else if (e.has(Feature::programWarnings)) {
                // (Games 16 and 17: a test of no kind gives the error routine's warning each
                // time the record runs, its words and module from the package, and sets nothing.)
                e.programWarning(e.placedText("program-error", "value_kind"), e.placedText("program-error", "value_module"));
            }
            if (any) e.setFlag(flag_, kTrue);
            finish();
            return;
        }
        // (A value numbered beyond the table is tested by nothing; the original notes an error.)
        const ValueTable table = valueTable(e);
        const double tested = size_t(index_) < table.singles + table.combos ? e.value(index_) : kNoValue;
        if (tested != kNoValue && holds(e, tested)) e.setFlag(flag_, kTrue);
        finish();
    }

private:
    bool compare(double a, double b) const {
        switch (condition_) {
            case 0: case 5: return a == b;
            case 1: return a < b;
            case 2: return a > b;
            case 3: case 6: return a >= b;
            case 4: case 7: return a <= b;
            default: return false;
        }
    }
    bool holds(Engine& e, double tested) const {
        std::vector<uint8_t> indices;
        if (kind_ == 0) {  // every combined value
            for (size_t i = 0; i < valueTable(e).combos; ++i) indices.push_back(uint8_t(valueTable(e).singles + i));
        } else if (kind_ == 1) {  // every single value
            for (size_t i = 0; i < valueTable(e).singles; ++i) indices.push_back(uint8_t(i));
        } else {
            indices.assign(others_.begin(), others_.end());
        }
        // (Against numbers written in the record: each of the five that is not "none" is tried, as the original of
        // game 12 does; the forms that compare with a product use the first two numbers, once.)
        if (kind_ == 3 && condition_ >= 5) return compare(tested, double(others_[0]) * others_[1] / 100.0);
        for (uint8_t i : indices) {
            if (i == valueTable(e).none) continue;
            if (kind_ <= 1 && i == index_) continue;
            double other;
            if (kind_ == 3) {  // against the number itself
                other = double(i);
            } else {
                other = e.value(i);
                if (other == kNoValue) continue;
            }
            if (compare(tested, other)) return true;
        }
        return false;
    }

    uint8_t index_ = 0, kind_ = 0, condition_ = 0;
    std::array<uint8_t, 5> others_{};
    int16_t flag_ = kNoFlag;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_flags.inc).
    void facts(std::vector<Fact>& out) const override;
    // (The game's "none" among the numbers written, for the facts.)
    void readWith(In& in, Engine& e) override {
        read(in);
        none_ = valueTable(e).none;
    }
    uint8_t none_ = 0xFF;
#endif
};

// Sets the game's difficulty (0 junior, 1 senior) and a flag.
class DifficultyLevel : public Record {
public:
    void read(In& in) override {
        level_ = in.u16();
        flag_.label = in.s16();
        flag_.value = uint8_t(in.u16());
    }
    void execute(Engine& e) override {
        e.setDifficulty(level_);
        e.setFlag(flag_);
        done = true;
    }

private:
    uint16_t level_ = 0;
    Flag flag_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_flags.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// (Game 17) Sets one of several flags, picked by chance: each with its value and its chance in a hundred (the
// chances adding up to a hundred, as the original asks).
class RandomFlag : public Record {
public:
    struct Choice {
        Flag flag;
        uint32_t percent = 0;
    };
    void read(In& in) override {
        choices_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Choice& c : choices_) {
            c.flag.label = in.s16();
            c.flag.value = in.u8();
            c.percent = in.u32();
        }
    }
    void execute(Engine& e) override {
        if (!choices_.empty()) {
            const uint32_t roll = krol::UniformInt<uint32_t>(0, 99)(e.random());
            uint32_t sum = 0;
            const Choice* picked = &choices_.back();
            for (const Choice& c : choices_) {
                sum += c.percent;
                if (roll < sum) {
                    picked = &c;
                    break;
                }
            }
            e.setFlag(picked->flag);
        }
        done = true;
    }

private:
    std::vector<Choice> choices_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_flags.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

}  // namespace

void addFlagRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"set-value", made<SetValue>},
        {"set-value:combined", made<SetValueCombo>},
        {"value-test", made<ValueTest>},
        {"event-flags", made<EventFlags, false>},
        {"event-flags:short", made<EventFlags, true>},
        {"event-flags/two-characters", made<EventFlags, false, true>},
        {"event-flags:hotspot", made<EventFlagsHotspot, false, false>},
        {"event-flags:hotspot-cursor", made<EventFlagsHotspot, false, true>},
        {"event-flags:short-hotspot-cursor", made<EventFlagsHotspot, true, true>},
        {"event-flags:spots/interface-panels", made<EventFlagsHotspot, false, true, true>},
        {"table-index:set-value", made<EventFlagsHotspot, false, false, false, true>},
        {"difficulty", made<DifficultyLevel>},
        {"random-flag", made<RandomFlag>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_flags.inc"
#endif
