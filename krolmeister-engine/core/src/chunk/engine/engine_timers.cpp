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

// ── the day and the timers ───────────────────────────────────────────────

// A game with days (game 14's boot summary names an end-of-day flag): at the hour the day ends the flag is
// set; once the player is sent to bed, the clock goes to the waking hour, the day's value counts one more, and the
// flag is cleared. (As game 14 does.)
void Engine::tickDay() {
    if (boot_.endOfDayFlag == kNoFlag) return;
    if (!flag(boot_.endOfDayFlag, 1) && playerMinutes_ / 60 >= boot_.endOfDayHour) {
        setFlag(boot_.endOfDayFlag, 1);
    } else if (sleepAsked_) {
        sleepAsked_ = false;
        playerMinutes_ = uint32_t(boot_.wakeHour) * 60;
        const double day = values_[boot_.dayValue];
        values_[boot_.dayValue] = (day == kNoValue ? 0 : day) + 1;
        // (Game 14: the engine counts the days itself, from 0 at a new game, and a new day
        // writes its count into the day value, over whatever the record that asked for it wrote there.)
        if (has(Feature::dayCount)) values_[boot_.dayValue] = ++dayCount_;
        setFlag(boot_.endOfDayFlag, 0);
        log("a new day: " + std::to_string(int(values_[boot_.dayValue])));
    }
}

// Follows the original: a counting timer moves on; one that has been given a time sets its
// flags, plays its sound and shows its line when that time comes, once, and is then cleared or
// left counting, as it was told.
void Engine::tickTimers(uint32_t deltaMs) {
    for (Timer& t : timers_) {
        if (!t.counting()) continue;
        t.elapsedMs += deltaMs;
        bool cleared = false, clearAfter = false;
        // (Game 12: an alarm at no time never acts, and one that clears the timer does so
        // only after every alarm due in the same tick has acted.)
        const bool alarmsTogether = has(Feature::alarmsActTogether);
        for (size_t a = 0; a < t.alarms.size() && !cleared; ++a) {
            if (t.alarms[a].fired || t.alarms[a].atMs > t.elapsedMs) continue;
            if (alarmsTogether && t.alarms[a].atMs == 0) continue;
            if (!t.alarms[a].set) continue;  // (an entry of no kind never acts)
            const Timer::Alarm alarm = t.alarms[a];
            t.alarms[a].fired = true;
            log("timer " + std::to_string(&t - timers_.data()) + " reached " + std::to_string(alarm.atMs) + " ms");
            for (const auto& [flag, value] : alarm.flags) setFlag(flag, uint8_t(value));
            std::vector<std::string> names;
            for (const std::string& name : alarm.sounds) {
                if (!name.empty() && lowerAscii(name) != "no sound") names.push_back(name);
            }
            if (!names.empty()) {
                const size_t pick = krol::UniformInt<size_t>(0, names.size() - 1)(random_);
                playSound(names[pick], alarm.channel, 1, alarm.volume);
                // (Games 12 to 14: the sound's words, from the autotext, else the
                // conversation texts, with an end mark, written as the sound record with several names writes its
                // own: in 12 as its words, in 13 and 14 as its words in the bar's strip. Game 15:
                // the words from its one table, with an end mark, in the strip while captions are on. Games 16
                // to 18: the words as they are, put in the caption control.)
                if (textTablesApart() && has(Feature::alarmWords)) {
                    const std::string words = spokenText(names[pick]);
                    if (!words.empty() && has(Feature::alarmWordsPlain)) showSpokenOn(words + "<e>", alarm.channel);
                    else if (!words.empty()) showSpokenOn(words + "<e>", alarm.channel, CaptionPlace::Strip, has(Feature::alarmWordsUncaptioned));
                } else if (has(Feature::alarmWordsInStrip)) {
                    const std::string words = spokenText(names[pick]);
                    if (!words.empty()) showSpokenOn(words + "<e>", alarm.channel, CaptionPlace::Strip, false);
                } else if (has(Feature::alarmWordsAsTheyAre)) {
                    const std::string words = spokenText(names[pick]);
                    if (!words.empty()) showSpokenOn(words, alarm.channel);
                }
            }
            if (alarm.clears && alarmsTogether) {
                clearAfter = true;
            } else if (alarm.clears) {
                t = Timer{};
                cleared = true;
            }
        }
        if (clearAfter) {
            t = Timer{};
            cleared = true;
        }
        if (cleared) continue;
        if (!t.armed() || t.targetMs == 0 || t.fired || t.targetMs > t.elapsedMs) continue;
        t.fired = true;
        for (const auto& [flag, value] : t.flags) setFlag(flag, uint8_t(value));
        t.flags.clear();
        log("timer " + std::to_string(&t - timers_.data()) + " reached its time");
        if (t.sound != "NO SOUND") playSound(t.sound, t.channel, t.loops, t.volume);
        std::string line = t.textKey.empty() ? "" : text(t.textKey);
        if (line.empty()) line = t.text;
        if (!line.empty()) showSpoken(line);
        if (t.state == Timer::kFireAndClear) t = Timer{};
        else t.state = Timer::kRunning;
    }
}

}  // namespace krol::game
