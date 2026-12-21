// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── the player's clock and the timers ───────────────────────────────────

// Works one of the timers, in the later form of the record: start it, clear it, hold it, change its
// time, or give it a time at which it sets flags and plays a sound (and, for one kind, is then cleared).
class TimerCommand : public Record {
public:
    // timeWithMs: game 14's, which adds the milliseconds to the time and takes a time from the boot data only
    // above the mark, not at it.
    // countedAlarm: game 16's (as in the original): an alarm's sounds are counted (three at most),
    // then come the channel, a field of four bytes (left unused; 1 in the records looked at) and the volume, and its
    // flags are counted with values of two bytes (ten at most).
    explicit TimerCommand(bool timeWithMs = false, bool countedAlarm = false) : timeWithMs_(timeWithMs || countedAlarm), countedAlarm_(countedAlarm) {}
    void read(In& in) override {
        index_ = in.s16();
        command_ = in.s16();
        if (countedAlarm_) {
            // (Games 16 and 17: the reader's checks give the error routine's warnings (see
            // ReadWarning). A command of no kind (below 0 or above 7), or more than three sounds, stops the reading
            // there, so the loader's size check drops the record too; more than ten flags is warned of and the record
            // kept, the loader not asking the reader's answer; game 17 also warns of each flag of the generic range
            // (1010 to 1059). The other engines keep their reading.)
            const bool checked = in.warningsGame() != WarningsForm::none;
            if (checked && (command_ < kStart || command_ > kSet)) {
                in.warn("timer_command", "timer_module");
                return;
            }
            if (command_ == kStart || command_ == kClear || command_ == kHold) return;
            hours_ = in.s16();
            minutes_ = in.s16();
            seconds_ = in.s16();
            milliseconds_ = in.s16();
            if (command_ != kOnce && command_ != kAndOn) return;
            const int16_t sounds = in.s16();
            if (sounds > 3 && checked) {
                in.warn("timer_sounds", "timer_module");
                return;
            }
            if (sounds > 3) throw Error("a timer's alarm with more than three sounds");
            // (the rest stay empty: unpicked)
            for (int16_t i = 0; i < sounds; ++i) alarm_.sounds[size_t(i)] = in.name();
            alarm_.channel = in.u16();
            in.skip(4);
            alarm_.volume = in.u16();
            const int16_t flags = in.s16();
            for (int16_t f = 0; f < flags; ++f) {
                const int16_t flag = in.s16();
                alarm_.flags.emplace_back(flag, in.s16());
            }
            if (checked && flags > 10) {
                in.warn("timer_flags", "timer_module");
            } else if (in.warningsGame() == WarningsForm::moduleForEachList) {
                for (const auto& entry : alarm_.flags) {
                    if (entry.first >= 1010 && entry.first <= 1059) in.warn("timer_generic", "timer_module");
                }
            }
            return;
        }
        if (command_ == kOnce || command_ == kAndOn || command_ == kAdd || command_ == kTakeAway || command_ == kSet) {
            hours_ = in.s16();
            minutes_ = in.s16();
            seconds_ = in.s16();
            milliseconds_ = in.s16();  // (used from game 14 on)
        }
        if (command_ == kOnce || command_ == kAndOn) {
            alarm_.volume = in.u16();
            alarm_.channel = in.u16();
            for (std::string& sound : alarm_.sounds) sound = in.name();
            const uint16_t flags = in.u16();
            for (uint16_t f = 0; f < flags; ++f) {
                const int16_t flag = in.s16();
                alarm_.flags.emplace_back(flag, in.s16());
            }
        }
    }
    void execute(Engine& e) override {
        Timer& t = e.timer(size_t(std::max<int16_t>(index_, 0)));
        int32_t seconds = seconds_;
        if (timeWithMs_ ? seconds > kTimerDurationBase : seconds >= kTimerDurationBase) {
            const size_t which = size_t(seconds - kTimerDurationBase);
            if (which >= e.boot().timerDurations.size()) KROL_FALLBACK("chunk.timer.duration_index", std::to_string(seconds));
            seconds = which < e.boot().timerDurations.size() ? e.boot().timerDurations[which] : 0;
        }
        const uint32_t ms = uint32_t(std::max<int32_t>(0, (hours_ * 3600 + minutes_ * 60 + seconds) * 1000 + (timeWithMs_ ? milliseconds_ : 0)));
        // (Up to game 15: every command but start needs a counting timer. From game 16: any timer that is not off,
        // held included.)
        const bool acts = e.has(Feature::timerCommandsWhileHeld) ? t.state != Timer::kOff : t.counting();
        if (command_ == kStart) {
            if (!t.counting()) t.state = Timer::kRunning;
        } else if (acts) {
            switch (command_) {
                case kClear:
                    t = Timer{};
                    break;
                case kHold:
                    t.state = Timer::kHeld;
                    break;
                case kAdd:
                    // (Game 12: the time is added to the timer's hours, minutes and seconds
                    // and the time gone is worked out from them again, so what was below a second goes.)
                    if (e.has(Feature::timerWholeSeconds)) t.elapsedMs = (t.elapsedMs / 1000 + ms / 1000) * 1000;
                    else t.elapsedMs += ms;
                    break;
                case kTakeAway:
                case kSet:
                    t.elapsedMs = command_ == kSet ? ms : t.elapsedMs > ms ? t.elapsedMs - ms : 0;
                    // A time that is ahead again will be acted at again.
                    for (Timer::Alarm& a : t.alarms) {
                        if (a.atMs > t.elapsedMs) a.fired = false;
                    }
                    break;
                case kOnce:
                case kAndOn: {
                    Timer::Alarm a = alarm_;
                    a.atMs = ms;
                    a.clears = command_ == kOnce;
                    // (Game 12: an alarm the same as one already set, in its time, volume,
                    // channel, kind and flags, is not added again; a timer holds 20 at most.)
                    if (e.has(Feature::alarmsNotDoubled)) {
                        const bool twin = std::any_of(t.alarms.begin(), t.alarms.end(), [&](const Timer::Alarm& b) {
                            return b.atMs == a.atMs && b.volume == a.volume && b.channel == a.channel && b.clears == a.clears &&
                                   b.flags == a.flags;
                        });
                        if (twin || t.alarms.size() >= 20) break;
                    }
                    t.alarms.push_back(std::move(a));
                    break;
                }
                default:
                    break;
            }
        }
        finish();
    }

private:
    enum { kStart = 0, kClear = 1, kOnce = 2, kAndOn = 3, kHold = 4, kAdd = 5, kTakeAway = 6, kSet = 7 };
    int16_t index_ = 0, command_ = 0;
    int16_t hours_ = 0, minutes_ = 0, seconds_ = 0, milliseconds_ = 0;
    bool timeWithMs_ = false, countedAlarm_ = false;
    Timer::Alarm alarm_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_timers.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Sets the player's clock to an hour and minute, or moves it on by so many.
class BumpPlayerClock : public Record {
public:
    // (game 16's: a mode, 1 to set and 2 to add, then the hours, the minutes and two more
    // fields of two bytes that every record of the game has at -4, as in the original and left unused.)
    explicit BumpPlayerClock(bool modeWord = false) : modeWord_(modeWord) {}
    void read(In& in) override {
        const uint8_t mode = in.u8();
        mode_ = mode;
        relative_ = modeWord_ ? mode == 2 : mode != 0;
        known_ = !modeWord_ || mode == 1 || mode == 2;  // (game 16: any other mode does nothing)
        hours_ = in.s16();
        minutes_ = in.s16();
        if (modeWord_) in.skip(4);
    }
    void execute(Engine& e) override {
        if (e.has(Feature::clockRecordKeepsDay)) {
            // (Game 1: mode 1 sets the clock's hours and minutes, 2 adds to them, any
            // other does nothing; the day word is left as it is, the clock's step then carrying minutes into hours and
            // hours past 24 into the day, and below 0 back out of it while the day is above 0.)
            if (mode_ == 1 || mode_ == 2) {
                const int32_t day = int32_t(e.playerMinutesInAll() / (24 * 60)) * 24 * 60;
                const int32_t amount = hours_ * 60 + minutes_;
                int32_t to = day + (mode_ == 2 ? int32_t(e.playerMinutesInAll()) - day + amount : amount);
                if (to < 0) to = (to % (24 * 60) + 24 * 60) % (24 * 60);
                e.setPlayerMinutes(uint32_t(to));
            }
            finish();
            return;
        }
        if (!known_ && e.has(Feature::clockRecordUnknownEnds)) {
            finish();
            return;
        }
        // (Games 2 to 15: mode 1 sets the clock's hours and minutes and 2 adds to
        // them; in games 2 to 6 any other mode does nothing; from game 7 on 3 switches the frame's clock off (its wait
        // ended first), 4 on, 5 on and then sets, 6 on and then adds, and any other does nothing.
        // See Engine::setClockOff.)
        if (e.has(Feature::clockRecordModes)) {
            const bool switches = e.has(Feature::clockRecordSwitches);
            const int32_t amount = hours_ * 60 + minutes_;
            if (switches && (mode_ == 3 || mode_ == 4 || mode_ == 5 || mode_ == 6)) e.setClockOff(mode_ == 3);
            if (mode_ == 1 || (switches && mode_ == 5)) e.setPlayerMinutes(uint32_t(amount));
            if (mode_ == 2 || (switches && mode_ == 6)) e.setPlayerMinutes(uint32_t(int32_t(e.playerMinutes()) + amount));
            finish();
            return;
        }
        const int32_t amount = hours_ * 60 + minutes_;
        e.setPlayerMinutes(uint32_t(relative_ ? int32_t(e.playerMinutes()) + amount : amount));
        finish();
    }

private:
    bool modeWord_;
    uint8_t mode_ = 0;
    bool relative_ = false, known_ = true;
    int16_t hours_ = 0, minutes_ = 0;
};

// Clears a timer and, to start it, sets it running from zero.
class ResetTimer : public Record {
public:
    explicit ResetTimer(bool start) : start_(start) {}
    void read(In& in) override { index_ = in.u8(); }
    void execute(Engine& e) override {
        e.timer(index_) = Timer{};
        if (start_) e.timer(index_).state = Timer::kRunning;
        finish();
    }

private:
    bool start_;
    uint8_t index_ = 0;
};

// Works one of the timers, emulating the original's behavior: clear it, start or hold it, move
// its time on or back, or give it a time at which it sets flags, plays a sound and shows text.
class TimerControl : public Record {
public:
    void read(In& in) override {
        index_ = in.u16();
        command_ = in.u16();
        hours_ = in.s16();
        minutes_ = in.s16();
        seconds_ = in.s16();
        in.skip(2);
        sound_.readNormal(in);
        textKey_ = in.name();
        text_ = in.name(100);
        const uint16_t flags = in.u16();
        for (uint16_t f = 0; f < flags; ++f) {
            const int16_t flag = in.s16();
            flags_.emplace_back(flag, in.s16());
        }
    }
    void execute(Engine& e) override {
        enum { kClear, kStart, kHold, kAdd, kTakeAway, kTimeThenClear, kTimeThenRun };
        Timer& t = e.timer(index_);
        // A number of seconds from 5000 up names one of the game's own lengths of time.
        int32_t seconds = seconds_;
        if (seconds >= kTimerDurationBase) {
            const size_t which = size_t(seconds - kTimerDurationBase);
            if (which >= e.boot().timerDurations.size()) KROL_FALLBACK("chunk.timer.duration_index", std::to_string(seconds));
            seconds = which < e.boot().timerDurations.size() ? e.boot().timerDurations[which] : 0;
        }
        const bool live = t.counting() || t.state == Timer::kHeld;
        switch (command_) {
            case kClear:
                t = Timer{};
                break;
            case kStart:
                t.state = Timer::kRunning;
                break;
            case kHold:
                t.state = Timer::kHeld;
                break;
            case kAdd:
            case kTakeAway:
                if (live) {
                    // The original keeps hours, minutes and seconds apart, adds or takes away in
                    // each, stops each at zero, and drops the part of a second.
                    const int32_t sign = command_ == kAdd ? 1 : -1;
                    const int32_t h = std::max<int32_t>(0, int32_t(t.elapsedMs / 3600000) + sign * hours_);
                    const int32_t m = std::max<int32_t>(0, int32_t(t.elapsedMs / 60000 % 60) + sign * minutes_);
                    const int32_t s = std::max<int32_t>(0, int32_t(t.elapsedMs / 1000 % 60) + sign * seconds);
                    t.elapsedMs = uint32_t(h) * 3600000u + uint32_t(m) * 60000u + uint32_t(s) * 1000u;
                }
                break;
            case kTimeThenClear:
            case kTimeThenRun:
                if (t.state == Timer::kRunning) {
                    t.targetMs = uint32_t(std::max<int32_t>(0, hours_ * 3600000 + minutes_ * 60000 + seconds * 1000));
                    t.sound = sound_.name;
                    t.channel = sound_.channel;
                    t.loops = sound_.loops;
                    t.volume = sound_.volume;
                    t.textKey = textKey_;
                    t.text = text_;
                    t.flags = flags_;
                    t.fired = false;
                    t.state = uint8_t(command_);
                }
                break;
            default:
                break;
        }
        finish();
    }

private:
    uint16_t index_ = 0, command_ = 0;
    int16_t hours_ = 0, minutes_ = 0, seconds_ = 0;
    SoundRef sound_;
    std::string textKey_, text_;
    std::vector<std::pair<int16_t, int16_t>> flags_;
};

}  // namespace

void addTimerRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"timer-control/raycast-maze", made<TimerCommand>},
        {"timer-control/standalone-camera", made<TimerCommand, true>},
        {"timer-control/interface-panels", made<TimerCommand, false, true>},
        {"bump-clock", made<BumpPlayerClock>},
        {"bump-clock/interface-panels", made<BumpPlayerClock, true>},
        {"timer:start", made<ResetTimer, true>},
        {"timer-control", made<TimerControl>},
        {"timer:stop", made<ResetTimer, false>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_timers.inc"
#endif
