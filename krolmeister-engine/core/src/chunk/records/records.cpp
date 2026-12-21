// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

namespace krol::game {

namespace {

// ── records that only change engine switches, or that this pass skips ───

// Says whether the view is to be drawn anew (see Engine::render).
class MainRendering : public Record {
public:
    explicit MainRendering(bool on) : on_(on) {}
    void read(In& in) override { in.skip(1); }
    void execute(Engine& e) override {
        e.setMainRendering(on_);
        done = true;
    }

private:
    bool on_;
};

// The mechanics this engine has, by the names packages use for them (DD-013).
// Which record type number means which mechanic is the package's business;
// nothing here knows type numbers, games or original-engine versions.

std::unique_ptr<Record> make(const std::string& name) {
    static const std::map<std::string, Maker> mechanics = [] {
        std::map<std::string, Maker> all = {
            {"main-rendering:off", made<MainRendering, false>},
            {"main-rendering:on", made<MainRendering, true>},
        };
        addSceneChangeRecords(all);
        addFlagRecords(all);
        addInventoryRecords(all);
        addSoundRecords(all);
        addPictureRecords(all);
        addConversationRecords(all);
        addMovieRecords(all);
        addTextRecords(all);
        addTimerRecords(all);
        addPhoneRecords(all);
        addNotebookRecords(all);
        addMapRecords(all);
        addGameRecords(all);
        addBuildPuzzles(all);
        addTurningPuzzles(all);
        addTelephonePuzzles(all);
        addLockPuzzles(all);
        addWordPuzzles(all);
        addSortingPuzzles(all);
        addPiecePuzzles(all);
        addDrawingPuzzles(all);
        addBoardGamePuzzles(all);
        addMazePuzzles(all);
        addSkillGamePuzzles(all);
        addCoursePuzzles(all);
        addDevicePuzzles(all);
        addSceneAreaPuzzles(all);
        return all;
    }();
    const auto it = mechanics.find(name);
    return it == mechanics.end() ? nullptr : it->second();
}

void readDependencies(In& in, Record& record, Engine& engine) {
    std::vector<Dependency*> stack{&record.dependencies};
    // (Games 1 and 2: a condition is 12 bytes: the kind, label, value and "or" mark of a
    // byte each, then the four time words (hours, minutes, seconds, ms).)
    const bool narrow = in.units.condition == 12;
    while (in.remaining() >= in.units.condition) {
        Dependency d;
        if (narrow) {
            d.type = in.u8();
            d.label = int16_t(in.u8());
            d.condition = int16_t(in.u8());
            d.stored = d.condition;
            d.orNext = in.u8() != 0;
            // (Those games keep an item as 1 not held, 2 held, as game 1 does: the condition is turned into
            // the later engines' 0 and 1.)
            if (d.type == kDepInventory) d.condition = d.condition == 2 ? 1 : 0;
        } else {
            d.type = in.u16();
            d.label = in.s16();
            d.condition = in.s16();
            d.orNext = in.u16() != 0;
        }
        d.hours = in.s16();
        d.minutes = in.s16();
        d.seconds = in.s16();
        d.milliseconds = in.s16();
        if (d.type == kDepClose) {
            if (stack.size() > 1) stack.pop_back();
            continue;
        }
        if (d.type != kDepPlayerTime && d.type != kDepSceneCount && d.type != kDepOpen &&
            (d.hours != -1 || d.minutes != -1 || d.seconds != -1)) {
            int32_t seconds = d.seconds;
            // (Games 6 to 9: only game 9's condition loader names the summary's
            // lengths of time from 5000 up; games 6 to 8 take the seconds as they are.)
            const bool namedLengths = engine.has(Feature::namedTimeLengths);
            if (namedLengths && (d.type == kDepTimerLess || d.type == kDepTimerGreater) && seconds >= kTimerDurationBase) {
                const size_t index = size_t(seconds - kTimerDurationBase);
                if (index < engine.boot().timerDurations.size()) seconds = engine.boot().timerDurations[index];
                else KROL_FALLBACK("chunk.condition.duration_index", std::to_string(seconds));
            }
            d.timeMs = ((int64_t(d.hours) * 60 + d.minutes) * 60 + seconds) * 1000 + d.milliseconds;
        }
        stack.back()->children.push_back(std::move(d));
        if (stack.back()->children.back().type == kDepOpen) stack.push_back(&stack.back()->children.back());
    }
}

void evaluateLeaf(Dependency& d, Record& record, Engine& e, bool atClick);

// Whether a timer's time is compared at all by the conditions on it (at, below or above a time): while it counts, or,
// where the timer conditions hold while the timer is not off, while it is held too.
bool timerTimeTested(const Timer& t, const Engine& e) {
    return e.has(Feature::timerConditionNotOff) ? t.state != Timer::kOff : t.counting();
}

void evaluateOne(Dependency& d, Record& record, Engine& e, bool atClick) {
    if (d.type == kDepOpen || &d == &record.dependencies) {
        for (Dependency& c : d.children) evaluateOne(c, record, e, atClick);
        // A run of dependencies joined by "or" holds if any one of them does.
        // (Game 1: only neighbors that both carry the "or" mark are joined. Game V01: a marked condition is joined
        // with the next, as in the later games.)
        auto& kids = d.children;
        const bool bothMarked = e.has(Feature::conditionsHeldOnceMet) && !e.has(Feature::orMarkJoinsNext);
        d.satisfied = true;
        for (size_t i = 0; i < kids.size();) {
            size_t end = i;
            bool any = kids[i].satisfied;
            while (kids[end].orNext && end + 1 < kids.size() && (!bothMarked || kids[end + 1].orNext)) {
                ++end;
                any = any || kids[end].satisfied;
            }
            if (!any) d.satisfied = false;
            i = end + 1;
        }
        return;
    }
    // (Game 11: its condition test knows no kinds 7, 8, 10, 18 or 19 (the groups' open and close
    // are taken before it); such a kind is reported as unrecognized and the game quits. No record of game 11 has
    // one.)
    if (e.has(Feature::unknownConditionQuits) && (d.type == 7 || d.type == 8 || d.type == kDepPlayerDay || d.type == kDepOpen || d.type == kDepClose)) {
        d.satisfied = false;
        e.endProgram("unrecognized condition kind " + std::to_string(d.type));
        return;
    }
    // (Game 1: kind 0 and every kind above 15 hold.)
    if (e.has(Feature::conditionsHeldOnceMet) && d.type > kDepDifficulty) {
        d.satisfied = true;
        return;
    }
    // (Game 1: each condition of a record has a held mark, set when it holds; a
    // marked condition is not tested again until the record ends, a repeating record then clearing every mark
    // (Record::finish, Dependency::reset). The item-in-hand kind is left to the click, where the game tests the
    // wanted item. Game 2 keeps the same marks with the rest of its condition test as later games.)
    const bool heldMarks = (e.has(Feature::conditionsHeldOnceMet) || e.has(Feature::conditionHeldMarks)) && d.type != kDepCursor;
    if (heldMarks && d.held) {
        d.satisfied = true;
        return;
    }
    evaluateLeaf(d, record, e, atClick);
    if (heldMarks && d.satisfied) d.held = true;
}

// (Games 16 to 18: the condition test's shared compare, the record's
// value (a) against the game's (b), both as doubles, by a modifier: 0 equal (to a thousandth), 1 a below b, 2 a at
// or below b, 3 a above b, 4 a at or above b, 5 not equal (by more than a thousandth). Any other modifier is the
// error routine's fatal error, its error and module the game's words (the package's), and the game ends.)
bool compareByModifier(Engine& e, double a, double b, int modifier) {
    switch (modifier) {
        case 0: return std::fabs(a - b) <= 0.001;
        case 1: return a < b;
        case 2: return a <= b;
        case 3: return a > b;
        case 4: return a >= b;
        case 5: return std::fabs(a - b) > 0.001;
        default:
            e.endProgram("a condition with an invalid modifier", e.placedText("program-error", "condition_modifier"),
                         e.placedText("program-error", "condition_module"));
            return false;
    }
}

void evaluateLeaf(Dependency& d, Record& record, Engine& e, bool atClick) {
    // (Game V01: with the INI's DebugOutput set, an item or event flag condition whose stored
    // value is neither 1 nor 2 is tested no further: the game's error box with the record's number and description,
    // then the game ends. Without the setting such a value tests as "not held" or "not set". The shipped records'
    // conditions hold only 1 and 2.)
    if (e.has(Feature::conditionValueBox) && e.debugOutput() && (d.type == kDepInventory || d.type == kDepEvent) && d.stored != 1 && d.stored != 2) {
        e.invalidConditionBox(record, d.type == kDepInventory);
        d.satisfied = false;
        return;
    }
    switch (d.type) {
        case kDepNone:
            d.satisfied = true;
            break;
        case kDepInventory:
            // As in the original, an item in the hand counts as carried: "carried" holds if it is in the
            // inventory or in the hand, and "not carried" only if it is in neither.
            // (Game 15: the hours field names the character whose things are looked at, 9
            // the one played.)
            if (!e.boot().players.empty() && d.hours >= 0 && d.hours != Engine::kPlayingCharacter) {
                d.satisfied = e.characterHasItem(uint8_t(d.hours), d.label) == (d.condition != 0);
                break;
            }
            d.satisfied = (e.hasItem(d.label) || e.heldItem() == d.label) == (d.condition != 0);
            break;
        case kDepEvent:
            d.satisfied = e.flag(d.label, uint8_t(d.condition));
            // (Game 1: the flag at its value and the game's clock since the new
            // game, kept in the saved game, at least the entry's time; the game keeps no time of a flag's setting.)
            if (e.has(Feature::conditionsHeldOnceMet)) d.satisfied = d.satisfied && int64_t(e.totalTimeMs()) >= d.timeMs;
            break;
        case 7:
        case 8:
            // (Game 1: a dword of the game state's table equal to the value byte,
            // kind 7 from its first entry, kind 8 from its second, by the label. The first two are written only by the
            // new game, as 0; the third holds the difficulty word and, above it, the hints left at the first
            // difficulty; the fourth the hints left at the second and third. Past them come the last hint's number and
            // the slider puzzle's own marks and tile order, which Krolmeister keeps in other forms; no record of game 1
            // has a kind 7 or 8 condition at all, so they read 0 here. Other engines have no such kind.)
            if (e.has(Feature::conditionsHeldOnceMet)) {
                const int32_t at = int32_t(d.label) + (d.type == 8 ? 1 : 0);
                std::array<int32_t, 3> hints{};
                const std::string kept = e.keptText("hints left");
                for (size_t i = 0, p = 0; i < hints.size(); ++i) {
                    if (kept.empty()) {
                        hints[i] = e.boot().hintsAtStart[i];
                        continue;
                    }
                    while (p < kept.size() && kept[p] == ' ') ++p;
                    size_t used = 0;
                    try {
                        hints[i] = std::stoi(kept.substr(p), &used);
                    } catch (const std::exception&) {
                        hints[i] = 0;
                    }
                    p += used;
                }
                const auto pair = [](int32_t low, int32_t high) { return uint32_t(low & 0xFFFF) | (uint32_t(high & 0xFFFF) << 16); };
                const uint32_t held = at == 2 ? pair(int32_t(e.difficulty()), hints[0]) : at == 3 ? pair(hints[1], hints[2]) : 0;
                d.satisfied = held == uint32_t(uint8_t(d.condition));
                break;
            }
            d.satisfied = false;
            break;
        case kDepLogic:
            // (Games 1 to 10: the logic conditions are the conversation's reply marks; game 1
            // tests the mark at its value and the clock since its setting at least the entry's time. Other games keep
            // none: a condition on one holds only at "not set".)
            d.satisfied = e.logicCondition(d.label, uint8_t(d.condition), d.timeMs);
            break;
        case kDepGameTime:
            d.satisfied = int64_t(e.totalTimeMs()) >= d.timeMs;
            break;
        case kDepSceneTime:
            d.satisfied = int64_t(e.sceneTimeMs()) >= d.timeMs;
            break;
        case kDepPlayerTime: {
            const int32_t now = int32_t(e.playerMinutes());
            if (e.has(Feature::conditionsHeldOnceMet)) {
                // (Game 1: two separate compares, the player clock's
                // minutes at least the entry's minutes word and its hours at least the entry's
                // hours word; no value mode.)
                d.satisfied = now % 60 >= d.minutes && now / 60 % 24 >= d.hours;
                break;
            }
            const int32_t at = d.hours * 60 + d.minutes;
            const int32_t until = d.seconds * 60 + d.milliseconds;
            switch (d.condition) {
                case 0: d.satisfied = at <= now; break;
                case 1: d.satisfied = at >= now; break;
                case 2: d.satisfied = at == now; break;
                case 3: d.satisfied = at <= until ? (now >= at && now <= until) : (now >= at || now <= until); break;
                default: KROL_FALLBACK("chunk.condition.modifier", std::to_string(d.type) + " " + std::to_string(d.condition)); d.satisfied = false; break;
            }
            break;
        }
        case kDepSceneCount: {
            const int32_t count = int32_t(e.sceneCount(uint16_t(d.hours)));
            // (Games 16 to 18: the count goes to the condition test's
            // shared compare with the minutes word, by the modifier in the ms word; see compareByModifier.)
            if (e.has(Feature::conditionModifier)) {
                d.satisfied = compareByModifier(e, d.minutes, count, d.milliseconds);
                break;
            }
            // (Game 1: modifier 1 holds when the minutes word is below the count,
            // 2 when above it - the other way round from the later games.)
            const bool reversedModifiers = e.has(Feature::conditionsHeldOnceMet);
            switch (d.milliseconds) {
                case 1: d.satisfied = reversedModifiers ? d.minutes < count : d.minutes > count; break;
                case 2: d.satisfied = reversedModifiers ? d.minutes > count : d.minutes < count; break;
                case 3: d.satisfied = d.minutes == count; break;
                default: KROL_FALLBACK("chunk.condition.modifier", std::to_string(d.type) + " " + std::to_string(d.condition)); d.satisfied = false; break;
            }
            break;
        }
        case kDepPlayerDay:
            // (Game 1: once a day. The record keeps a day, none as the scene loads;
            // the first test stores the day and holds, a later one holds only on a later day, storing it and clearing
            // the held marks of the record's player-clock conditions, so that they must hold again. The day is the
            // game's day word: 0 at a new game, one more each time the clock passes midnight, kept as the clock is
            // set or moved on (BumpPlayerClock), which the player clock's whole days are.)
            if (e.has(Feature::conditionsHeldOnceMet)) {
                const int32_t today = int32_t(e.playerDays());
                const bool later = record.onceADayDay >= 0 && today > record.onceADayDay;
                d.satisfied = record.onceADayDay < 0 || later;
                if (d.satisfied) record.onceADayDay = today;
                if (later) {
                    std::vector<Dependency*> walk{&record.dependencies};
                    while (!walk.empty()) {
                        Dependency* at = walk.back();
                        walk.pop_back();
                        for (Dependency& c : at->children) {
                            if (c.type == kDepPlayerTime) c.held = c.satisfied = false;
                            walk.push_back(&c);
                        }
                    }
                }
                break;
            }
            // In a game with things to spend, this number is a test of how much there is of one: the
            // amount to compare with is the condition's last number.
            if (e.hasResources()) {
                const bool other = !e.boot().players.empty() && d.hours >= 0 && d.hours != Engine::kPlayingCharacter;
                const double have = other ? e.characterResource(uint8_t(d.hours), size_t(std::max<int16_t>(d.label, 0)))
                                          : e.resource(size_t(std::max<int16_t>(d.label, 0)));
                const double want = d.milliseconds;
                switch (d.condition) {
                    // (Game 12: equal within a hundredth, the hundredth itself included.)
                    case 0: d.satisfied = e.has(Feature::equalWithinHundredthInclusive) ? std::fabs(have - want) <= 0.01 : std::fabs(have - want) < 0.01; break;
                    case 1: d.satisfied = have > want; break;
                    case 2: d.satisfied = have >= want; break;
                    case 3: d.satisfied = have < want; break;
                    case 4: d.satisfied = have <= want; break;
                    default: KROL_FALLBACK("chunk.condition.modifier", std::to_string(d.type) + " " + std::to_string(d.condition)); d.satisfied = false; break;
                }
                break;
            }
            d.satisfied = true;
            break;
        case kDepCursor:
            // (Game 16, as in the original: the condition's value says whether the item is to be in hand (1) or not
            // (0).)
            if (e.has(Feature::handConditionValue) && d.condition == 0) {
                d.satisfied = e.heldItem() != d.label;
                break;
            }
            if (!atClick && record.clickable()) {
                d.satisfied = true;
            } else {
                d.satisfied = e.heldItem() == d.label || (e.heldItem() == -1 && d.label == kStandardCursor);
                if (!d.satisfied) record.itemWanted = d.label;
                else if (e.heldItem() != -1) record.itemUsed = d.label;
            }
            break;
        case kDepTimeOfDay:
            // (Games V01 and 1: the label against the time of day word, which has three values.)
            if (e.has(Feature::timeOfDayThreeValued)) {
                d.satisfied = d.label == e.timeOfDay();
                break;
            }
            d.satisfied = d.label == (e.isDaytime() ? 0 : 1);
            break;
        case kDepTimerLess:
            if (e.boot().valueConditions) {
                // (Games 14 and 15: a test of a value of the table: the value (label)
                // against the number in the milliseconds field, or against another value of that number when the
                // hours field is 1; 0 equal (within a thousandth), 1 greater, 2 at least, 3 less, 4 at most. A value
                // never set is compared as it is kept, 9999; the value numbered 255 is none and reads as 0, but 255 in
                // the milliseconds field with the hours field 1 is kept as the number 255.)
                const auto valueAt = [&](int16_t index) {
                    return index == 0xFF ? 0.0 : e.value(size_t(uint16_t(index)));
                };
                const bool looseValueCompare = e.has(Feature::valueConditionLoose);
                const double v = valueAt(d.label);
                const double against = d.hours == 1 && !(looseValueCompare && uint16_t(d.milliseconds) == 0xFF) ? valueAt(d.milliseconds)
                                                                                                        : double(d.milliseconds);
                // (Game 15: the test fails on a value never set, on either side.)
                if (!e.boot().players.empty() && (v == kNoValue || against == kNoValue)) {
                    d.satisfied = false;
                    break;
                }
                switch (d.condition) {
                    case 0: d.satisfied = looseValueCompare ? std::fabs(v - against) <= 0.001 : v == against; break;
                    case 1: d.satisfied = v > against; break;
                    case 2: d.satisfied = v >= against; break;
                    case 3: d.satisfied = v < against; break;
                    case 4: d.satisfied = v <= against; break;
                    case 5: d.satisfied = std::fabs(v - against) > 0.001; break;  // (not equal, as in game 16)
                    default: KROL_FALLBACK("chunk.condition.modifier", std::to_string(d.type) + " " + std::to_string(d.condition)); d.satisfied = false; break;
                }
                break;
            }
            // (Game 1: kinds 13 and 14 compare the timer with no test that it runs.)
            // (Games 2 to 5: the one timer's time, running or not.)
            d.satisfied = (e.has(Feature::conditionsHeldOnceMet) || e.has(Feature::oneTimer) || e.timer(size_t(d.label)).counting()) &&
                          int64_t(e.timer(size_t(d.label)).elapsedMs) <= d.timeMs;
            break;
        case kDepTimerGreater:
        case kDepTimerAbove:
            d.satisfied = ((e.has(Feature::conditionsHeldOnceMet) && d.type == kDepTimerGreater) || e.has(Feature::oneTimer) ||
                           (d.type == kDepTimerAbove ? timerTimeTested(e.timer(size_t(d.label)), e) : e.timer(size_t(d.label)).counting())) &&
                          int64_t(e.timer(size_t(d.label)).elapsedMs) > d.timeMs;
            break;
        case kDepTimerActive:
            // (Game 16's scenes start a timer when it is not running (the cold outside, the warming inside the lodge's
            // door), and go on when it has stopped.)
            // (Game 16: the timer's state, 0 off, 1 running, 2 held, is compared with the
            // condition's first time word, and the state word says whether they must be equal or not. Games 12 to 15:
            // no value is read; the condition holds while the timer is not off, held included.)
            if (e.has(Feature::timerConditionState)) {
                const Timer& t = e.timer(size_t(d.label));
                const int16_t state = t.counting() ? 1 : t.state == Timer::kHeld ? 2 : 0;
                d.satisfied = (state == d.hours) == (d.condition != 0);
                break;
            }
            if (e.has(Feature::timerConditionNotOff)) {
                d.satisfied = e.timer(size_t(d.label)).state != Timer::kOff;
                break;
            }
            d.satisfied = e.timer(size_t(d.label)).counting();
            break;
        // (Games 12 to 18: the time conditions compare the time of a timer that is not off, held included.)
        case kDepTimerEquals:
            d.satisfied = timerTimeTested(e.timer(size_t(d.label)), e) && int64_t(e.timer(size_t(d.label)).elapsedMs) == d.timeMs;
            break;
        case kDepTimerBelow:
            d.satisfied = timerTimeTested(e.timer(size_t(d.label)), e) && int64_t(e.timer(size_t(d.label)).elapsedMs) < d.timeMs;
            break;
        case kDepDifficulty:
            d.satisfied = d.condition == int16_t(e.difficulty());
            break;
        case kDepCaptions:
            // As the original: 2 asks for captioning on, 1 for it off; no other value ever holds.
            d.satisfied = e.closedCaptions() ? d.condition == 2 : d.condition == 1;
            break;
        case kDepSound:
            d.satisfied = e.soundPlaying(d.label) == (d.condition == 1);
            break;
        case kDepRandom:
            if (!d.decided) {
                d.satisfied = krol::UniformInt<int>(0, 99)(e.random()) < d.condition;
                d.decided = true;
            }
            break;
        case kDepPlayer:
            // (Game 15: the character (label) is, or is not, the one played.)
            d.satisfied = (e.playingCharacterIndex() == uint8_t(d.label)) == (d.condition != 0);
            break;
        case kDepDefault:
            if (e.boot().valueConditions) {
                // (Game 14: holds while no record of this record's own type,
                // nor of the up to four further types its time fields name, has run in the scene; once it holds, it
                // holds on until the record next waits.)
                if (!d.decided) {
                    // (Games 14 and 17: the type tested is the condition's own label, and
                    // the further types are read in order up to the first that is 0.)
                    const bool typeRanByLabel = e.has(Feature::typeRanByLabel);
                    bool none = typeRanByLabel ? !(d.label >= 0 && d.label < 256 && e.typeRanThisScene(uint8_t(d.label))) : !e.typeRanThisScene(record.type);
                    for (int16_t extra : {d.hours, d.minutes, d.seconds, d.milliseconds}) {
                        if (typeRanByLabel && extra == 0) break;
                        if (extra > 0 && extra < 256) none = none && !e.typeRanThisScene(uint8_t(extra));
                    }
                    d.satisfied = none;
                    d.decided = none;
                }
                break;
            }
            d.satisfied = !e.previousRecordRan();
            break;
        default:
            KROL_FALLBACK("chunk.condition.unknown_kind", std::to_string(d.type) + " in " + std::to_string(record.type) + " " + record.description);
            d.satisfied = false;
            break;
    }
}

}  // namespace

std::unique_ptr<Record> detail::makeMechanic(const std::string& name) { return make(name); }

bool Dependency::timedWindow() const {
    if (type == kDepTimerEquals || type == kDepTimerBelow) return true;
    for (const Dependency& c : children) {
        if (c.timedWindow()) return true;
    }
    return false;
}

void Dependency::reset() {
    satisfied = held = false;
    for (Dependency& c : children) c.reset();
}

void Record::finish() {
    hasHotspot = false;
    state = State::Begin;
    if (repeats && !runsAgain) {
        // (Games 16 to 18: a record set to run again whose kind
        // cannot is run once; the runner gives the warning, see Engine::runRecordList.)
        refusedAgain = true;
        done = true;
    } else if (repeats) {
        done = false;
        active = false;
        dependencies.reset();
        // (Games 16 to 18: a record of run kind 3 waits a random time from its range before each later
        // run (see Engine::runRecordList).)
        waitAgain = againToMs > 0 && againToMs != againFromMs;
    } else {
        done = true;
    }
}

static bool typeCanRunAgain(uint8_t type) {
    // (Games 16 to 18: the record classes that answer that they can
    // run more than once: the scene changes (types 11, 15 to 21 and 25; 11 is made only in game 16, 21 only in 17 and
    // 18), the random films' control (46), the value setter (77), the two flag setters (90, 91), the timer's control
    // (104) and the sound stopper (148). Every other class answers no.)
    return type == 11 || (type >= 15 && type <= 21) || type == 25 || type == 46 || type == 77 || type == 90 ||
           type == 91 || type == 104 || type == 148;
}

void evaluate(Record& record, Engine& engine, bool atClick) {
    if (record.dependencies.children.empty()) {
        record.dependencies.satisfied = true;
        return;
    }
    record.itemWanted = -1;
    record.itemUsed = -1;
    evaluateOne(record.dependencies, record, engine, atClick);
}

std::unique_ptr<Record> loadRecord(const Bytes& chunk, Engine& engine, const Chunk* whole) {
    engine.noteInvalidRecord("");
    // (Game 16, and games 3 to 9 (games 3 and 6, whose loaders copy each type's own size from the scene file's
    // data with no bound): read in place in its file, so that its reading may go on past its
    // end; see In::readOn.)
    const bool readsOn = whole && whole->file && whole->data.size() == chunk.size() &&
                         engine.has(Feature::recordsReadOn);
    In in = readsOn ? In(whole->file->data() + whole->at, chunk.size()) : In(chunk);
    const std::string description = in.name(0x30);
    const uint8_t type = in.u8();
    const uint8_t execType = in.u8();
    const std::string mechanic = engine.mechanicName(type);
#ifdef KROL_TEST_TOOLS
    // (The content survey's skips are counted by the record type being read; see testhooks.h.)
    struct SurveyContext {
        explicit SurveyContext(std::string c) { testhooks::survey().context = std::move(c); }
        ~SurveyContext() { testhooks::survey().context.clear(); }
    } surveyContext(std::to_string(type) + " " + mechanic);
#endif
    std::unique_ptr<Record> record = make(mechanic);
    if (!record) {
        // A puzzle the engine cannot run is offered to the player to skip.
        if (const Engine::PuzzleInfo* puzzle = engine.puzzleInfo(mechanic)) record = makeUnbuiltPuzzle(mechanic, *puzzle);
    }
    if (!record) {
        engine.log("not run yet: " + (mechanic.empty() ? "record type " + std::to_string(type) + ", which the package does not name"
                                                       : mechanic) + " (" + description + ")");
        return nullptr;
    }
    record->description = description;
    record->type = type;
    record->execType = execType;
    // (Games 16 to 18: every run kind but 1 is set to run again, and
    // only the kinds that say they can do (typeCanRunAgain). The earlier engines run again kind 2 alone, every kind.)
    const bool repeatsUnlessOneShot = engine.has(Feature::runAgainByRecordType);
    record->repeats = repeatsUnlessOneShot ? execType != Record::kOneShot : execType == Record::kRepeating;
    record->runsAgain = !repeatsUnlessOneShot || typeCanRunAgain(type);
    record->puzzle = engine.puzzleInfo(mechanic) != nullptr;
    try {
        if (engine.has(Feature::conditionsFirst)) {
            // (game 16, as in the original: the conditions come first, as a count and that many
            // conditions of sixteen bytes, then a 32-byte mark ("EndOfDeps"), and the record's own data after them,
            // which it must fill exactly.)
            uint32_t count = in.u32();
            if (count > 4096 || in.remaining() < size_t(count) * 16 + 32) throw Error("its conditions run past its end");
            // (By the count alone, as the original's reader does, wherever the mark really lies: game 16's sound
            // "CRETUT_67a" counts one condition and has two before its mark, so its own data is read from the
            // wrong place and names no sound there, as it names none in the original.)
            Bytes conditions(size_t(count) * 16);
            for (uint8_t& b : conditions) b = in.u8();
            In just(conditions);
            readDependencies(just, *record, engine);
            in.skip(32);
            const size_t own = in.pos();
            // (Games 16 to 18: a record of run kind 3 starts its own data with the range of its wait before
            // each later run, two numbers of milliseconds, counted in its own data's size.)
            if (repeatsUnlessOneShot && execType == 3) {
                record->againFromMs = in.u32();
                record->againToMs = in.u32();
            }
            // (Games 16 and 17: the reader's data checks give the error routine's warnings,
            // kept for the record's first run, as the original reads it then.)
            ReadWarnings warnings;
            const WarningsForm game = engine.form<WarningsForm>(Layout::warningsForm);
            if (engine.has(Feature::programWarnings)) {
                warnings.game = game;
                warnings.debugOutput = engine.debugOutput();
                in.warnings = &warnings;
            }
            if (readsOn) in.readOn(whole->file->size() - whole->at, true);
            // (Game 17: its one rectangle reader takes the four numbers as written, and its
            // tests and drawing take right and bottom as just outside: PtInRect for places, widths of right less left
            // for films and pictures.)
            in.rectsAsWritten = engine.has(Feature::rectsAsWritten);
            record->readWith(in, engine);
            in.warnings = nullptr;
            record->readWarnings = std::move(warnings.list);
            if (in.readLeftover()) {
                engine.log("record type " + std::to_string(type) + " (" + description +
                           ") read past its scene file's end, into leftover memory");
            }
            if (in.remaining() != 0 || in.overran()) {
                // (With the size of its own data and the text at its start, the first name it holds, to find it by.)
                std::string text;
                for (size_t i = own; i < chunk.size() && i < own + 48; ++i) {
                    if (chunk[i] >= 0x20 && chunk[i] < 0x7F) text += char(chunk[i]);
                }
                if (std::getenv("KROL_UNREAD_HEX")) {
                    static const char* hex = "0123456789abcdef";
                    text += " ";
                    for (size_t i = 0x32; i < chunk.size(); ++i) text += std::string{hex[chunk[i] >> 4], hex[chunk[i] & 15]};
                }
                engine.log("record type " + std::to_string(type) + " (" + description + ") read with " +
                           (in.overran() ? std::to_string(in.pos() - chunk.size()) + " bytes past its end"
                                         : std::to_string(in.remaining()) + " bytes left unread") +
                           ", of " + std::to_string(chunk.size() - own) + " (" + text + ")");
                // (Games 16 to 18: a record is read as it would first
                // run, and one whose reading does not take its own data exactly gets the error routine's warning (its
                // words and module from the package) and is marked dropped, as with game 17's sound "CRY029U", whose
                // flags count one and hold two. Games 16 and 17: kept, the warning given at its first run, after its
                // reader's own (Engine::firstRunRefused); game 17 then never runs it, game 16 runs it that once.
                // Game 18: dropped as the scene loads (no record of game 18 is).)
                if (repeatsUnlessOneShot) {
                    const size_t size = chunk.size() - own;
                    const std::string text = Engine::fillForm(engine.placedText("program-error", "wrong_size"),
                                                              {uint32_t(in.pos() - own), uint32_t(size)}, {description});
                    if (game == WarningsForm::journalModuleForBoth || game == WarningsForm::moduleForEachList) {
                        record->readWarnings.push_back({{}, "ar_module", {}, {}, text});
                        record->wrongSize = true;
                        return record;
                    }
                    engine.programWarning(text, engine.placedText("program-error", "ar_module"));
                    return nullptr;
                }
            }
        } else {
            in.units = engine.recordUnits();
            // (Games 1 to 9, and games 10 and 11's one-frame changes 13 to 20: a scene-change type's place shows
            // the pointer the package's `record_pointers` names.)
            if (const int32_t pointer = engine.recordPointer(type); pointer >= 0) record->cursor = uint16_t(pointer);
            bool overran = false;
            if (readsOn) in.readOn(whole->file->size() - whole->at, true);
            try {
                record->readWith(in, engine);
            } catch (const RecordOverrun& ex) {
                engine.log(ex.what());
                overran = true;
            }
            // (Games 3 to 9: a record whose own data runs past its end has
            // taken the bytes after it, and the condition loader's leftover, the size less what was taken, wraps
            // below zero: not whole conditions, unless what was taken past the end is a whole number of conditions.)
            const bool pastEnd = in.overran() && engine.has(Feature::recordOverrunWraps);
            const bool wholePastEnd = pastEnd && (in.pos() - chunk.size()) % in.units.condition == 0;
            if (wholePastEnd) {
                // (Then, in game 3, the loader takes the wrapped count (about 268 million) and first
                // walks that many conditions from where the record's own data ended, in the bytes after it, looking
                // at each one's kind: an open parenthesis followed by a close one, or by one condition and a close one,
                // or a cursor condition followed by another when the first's word at 6 is 0, stops it with its message
                // (the game's form, from the package: the scene, the type, the count) and the end, as the scene
                // loads (as the condition error below). The walk reads on in the scene file and then past its end,
                // which is leftover memory: read as In::readOn's leftover bytes, which no kind matches, until their
                // span runs out and the reading stops with an error, the record dropped (game 3's piano of scene 502,
                // a scene nothing leads to).)
                const uint32_t count = (uint32_t(chunk.size()) - uint32_t(in.pos())) >> 4;
                int16_t before2 = 0, before1 = 0, word6Before1 = -1;
                for (uint32_t i = 0; i < count; ++i) {
                    int16_t kind = 0, word6 = 0;
                    try {
                        kind = in.s16();
                        in.skip(4);
                        word6 = in.s16();
                        in.skip(in.units.condition - 8);
                    } catch (const Error&) {
                        if (in.readLeftover()) {
                            engine.log("record type " + std::to_string(type) + " (" + description +
                                       ") read past its scene file's end, into leftover memory");
                        }
                        throw Error("the condition loader's walk of " + std::to_string(count) +
                                    " conditions runs on past the leftover bytes");
                    }
                    // (Each check met as the loader meets it, the earlier condition first: one around a single
                    // condition is found two on, the others one on.)
                    const bool oneInNest = before2 == 0x12 && before1 != 0x13 && kind == 0x13 && i >= 2;
                    const bool emptyNest = before1 == 0x12 && kind == 0x13 && i >= 1;
                    const bool twoCursors = before1 == 0x0b && kind == 0x0b && word6Before1 == 0 && i >= 1;
                    if (oneInNest || emptyNest || twoCursors) {
                        const char* which = oneInNest ? "one_in_nest" : emptyNest ? "empty_nest" : "two_cursors";
                        const std::string why = "record type " + std::to_string(type) + " (" + description +
                                                ") meets the condition loader's order check " + which +
                                                " in its walk past its end";
                        engine.log(why);
                        const std::string form = engine.placedText("conditions", which);
                        engine.noteInvalidRecord(form.empty() ? why
                                                 : Engine::fillForm(form, {uint32_t(engine.currentScene().scene),
                                                                           uint32_t(type), count}, {}));
                        return nullptr;
                    }
                    before2 = before1;
                    before1 = kind;
                    word6Before1 = word6;
                }
            }
            if (in.readLeftover()) {
                engine.log("record type " + std::to_string(type) + " (" + description +
                           ") read past its scene file's end, into leftover memory");
            }
            if (overran || pastEnd || in.remaining() % in.units.condition != 0) {
                // (Games 10 to 15: the condition loader,
                // given the record's size and what its own data took (both from the record's start), finds a leftover
                // that is not a whole number of 16-byte conditions, shows its message (the game's own form, from
                // the package: the scene, the type, the leftover's whole conditions, the size, what was taken) in a
                // message box and ends the game, as the scene loads (see Engine::noteInvalidRecord). The other
                // engines keep the error. Where games 10 and 11's conversation read past the record's end, what it took
                // depends on the memory after the record: the numbers shown then are what was read before the end
                // (only in game 10's scene 1020, which no record leads to). The box's caption is the game's
                // application title (Engine::loadScene). Games 3 to 9 the same (the same
                // message, box and end; the game's own form placed in games 3 to 9).)
                if (!engine.has(Feature::conditionErrorBox)) throw Error("unexpected length");
                const uint32_t size = uint32_t(chunk.size()), taken = uint32_t(in.pos());
                const uint32_t leftover = size - taken;
                const std::string why = "record type " + std::to_string(type) + " (" + description + ") leaves " +
                                        std::to_string(int32_t(leftover)) + " bytes that are not whole conditions";
                engine.log(why);
                // (A package that does not place the message has none: the reason is said in its place.)
                const std::string form = engine.placedText("conditions", "invalid");
                engine.noteInvalidRecord(form.empty() ? why
                                         : Engine::fillForm(form, {uint32_t(engine.currentScene().scene), uint32_t(type),
                                                                   leftover >> 4, size, taken}, {}));
                return nullptr;
            }
            readDependencies(in, *record, engine);
        }
    } catch (const Error& ex) {
        engine.log("record type " + std::to_string(type) + " (" + description + ") could not be read: " + ex.what());
        return nullptr;
    }
    return record;
}

}  // namespace krol::game
