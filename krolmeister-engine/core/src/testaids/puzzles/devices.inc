// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/devices.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

std::string MeterRecord::testText(const std::string& name) const {
    return name == "meter" ? std::to_string(shown_) : "";
}

void AdjustPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, won_);
    sceneFact(out, lost_.change, "lost");
    exitFacts(out, way_);
}

bool AdjustPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    e.changeScene(won_.change);
    e.setFlag(won_.flag);
    finish();
    return true;
}

// For tests: "up:N" and "down:N", the arrows of piece N; "test", the test control; "next", an arrow toward the
// levels of the first row giving the perfect result, or the test control once they are set; "perfect", those
// levels, one digit a piece.
bool AdjustPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const Rect* r = nullptr;
    if (name == "next") {
        r = &test_;
        for (const Row& row : table_) {
            if (row.result != perfect_) continue;
            for (size_t j = 0; j < pieces_.size() && j < row.levels.size(); ++j) {
                if (pieces_[j].level == row.levels[j]) continue;
                r = &pieces_[j].rects[pieces_[j].level < row.levels[j] ? 3 : 1];
                break;
            }
            break;
        }
    }
    if (name == "test") r = &test_;
    else if (int i = 0; numberAfter(name, "up:", i) && size_t(i) < pieces_.size()) r = &pieces_[size_t(i)].rects[3];
    else if (int i = 0; numberAfter(name, "down:", i) && size_t(i) < pieces_.size()) r = &pieces_[size_t(i)].rects[1];
    return middlePoint(r, x, y);
}

std::string AdjustPuzzle::testText(const std::string& name) const {
    if (name != "perfect") return "";
    for (const Row& row : table_) {
        if (row.result != perfect_) continue;
        std::string out;
        for (int16_t v : row.levels) out += std::to_string(v);
        return out;
    }
    return "";
}

void CameraAlbum::facts(std::vector<Fact>& out) const {
    sceneFact(out, way_.change, "exit");
}

// For tests: "take", "delete", "previous", "next", the buttons; "exit", the way out; "pictures", how many are on
// the roll.
bool CameraAlbum::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name == "exit" && !way_.area.empty()) {
        middlePoint(way_.area, x, y);
        return true;
    }
    static const char* const kNames[] = {"take", "delete", "previous", "next"};
    for (size_t i = 0; i < 4; ++i) {
        if (name != kNames[i]) continue;
        middlePoint(buttons_[i].at, x, y);
        return true;
    }
    return false;
}

std::string CameraAlbum::testText(const std::string& name) const {
    return name == "pictures" && engine_ ? std::to_string(engine_->phone().pictures().size()) : "";
}

void AnalogClockPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, slept_);
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

bool AnalogClockPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    sleep(e);
    return true;
}

// For tests: "knob" and "button"; and for the self-play aid, "for:SCENE" or "forflag:FLAG", the button where the
// sleep leads there (the alarm left as it is).
bool AnalogClockPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const bool forSleep = namesOutcome(name, slept_);
    const Rect* r = name == "knob" ? &hands_[2].place : name == "button" || forSleep ? &button_ : nullptr;
    if (state != State::Run || !r) return false;
    middlePoint(*r, x, y);
    return true;
}

std::string AnalogClockPuzzle::testText(const std::string& name) const { return name == "alarm" ? std::to_string(alarm_) : ""; }

// For tests: sets the alarm to an hour picked at random, as if the player had.
void SetClockPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool SetClockPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    alarmHour_ = uint16_t(krol::UniformInt<int>(0, 11)(e.random()));
    alarmMorning_ = krol::UniformInt<int>(0, 1)(e.random()) != 0;
    setting_ = true;
    leaving_ = false;
    state = State::Trigger;
    return true;
}

// For tests: "exit", the cancel button, which leaves the clock as it is; "alarm:HOUR" (0 to 23), the button toward
// setting the alarm to that hour: the alarm mode's button, then up until the alarm shows the hour, then set.
bool SetClockPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    if (name == "exit") return middlePoint(&buttonDest_[kCancelButton], x, y);
    int want = 0;
    if (!numberAfter(name, "alarm:", want) || want < 0 || want > 23) return false;
    if (stage_ == kTimeMode) return middlePoint(&buttonDest_[kAlarmButton], x, y);
    if (stage_ != kAlarmMode) return false;
    const int shown = alarmMorning_ ? (alarmHour_ == 11 ? 0 : alarmHour_ + 1) : (alarmHour_ == 11 ? 12 : alarmHour_ + 13);
    return middlePoint(&buttonDest_[shown == want ? kSetButton : kUpButton], x, y);
}

void HamRadioPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool HamRadioPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "button:N", button N (0 to 9 the digit keys 1 to 9 and 0, 10 connect, 11 dot, 12 dash, 13 send, 14 and 15
// clear); "switch" (and "exit", as it is the only way out), the off switch. Only while a button may be pressed.
bool HamRadioPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || stage_ != Stage::Open) return false;
    if (name == "switch" || name == "exit") return middlePoint(&switchDest_, x, y);
    int i = 0;
    if (!numberAfter(name, "button:", i) || i < 0 || size_t(i) >= buttonDest_.size()) return false;
    return middlePoint(&buttonDest_[size_t(i)], x, y);
}

// For tests: "password" and "code", the words sent; "frequency", the right station's digits; "length", the password's
// length the text is cut at; "text", what has been sent so far.
std::string HamRadioPuzzle::testText(const std::string& name) const {
    if (name == "password") return password_;
    if (name == "code") return codeWord_;
    if (name == "length") return std::to_string(passwordLength_);
    if (name == "text") return text_;
    if (name != "frequency") return "";
    std::string out;
    for (size_t i = 0; i < digits_; ++i) out += std::to_string(correct_.digits[i]);
    return out;
}

void EqualizerPuzzle::facts(std::vector<Fact>& out) const { exitFacts(out, exit_); }

void CuttingPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool CuttingPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next", the click toward every position cut to its wanted depth: at the first position not yet cut so
// deep, the lever to that depth and then the switch; on the way there, the lever up and the carriage's half toward it.
// Nothing while the motor runs or once all is cut ("busy"). "exit", the way out.
bool CuttingPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || stage_ != Stage::Open) return false;
    if (name == "exit") return middlePoint(&exitSpot_, x, y);
    if (name != "next" || motorOn_) return false;
    size_t target = positions_;
    for (size_t i = 0; i < positions_ && target == positions_; ++i) {
        if (depth_[i] < wanted_[i]) target = i;
    }
    if (target == positions_) return false;
    const auto middleOf = [&](const Rect& r, bool rightHalf) {
        x = rightHalf ? (r.left + r.right) / 2 + (r.right - r.left) / 4 : r.left + (r.right - r.left) / 4;
        y = (r.top + r.bottom) / 2;
        return true;
    };
    if (int32_t(target) != position_) {
        if (lever_ != 0) return middlePoint(&leverSpot_, x, y);
        return middleOf(positionRect_[size_t(position_)], int32_t(target) > position_);
    }
    if (lever_ != int32_t(wanted_[target])) return middlePoint(&leverSpot_, x, y);
    return middlePoint(&switchSpot_, x, y);
}

std::string CuttingPuzzle::testText(const std::string& name) const {
    return name == "busy" && state == State::Run && motorOn_ ? "1" : "";
}

// (No fact when the way out has no area: such a window is left only by the scene's own hotspots.)
void PeepholePuzzle::facts(std::vector<Fact>& out) const {
    if (!exitSpot_.empty()) exitFacts(out, exit_);
}

// For tests: "link:N", the middle of the first place leading to scene N (game 9's list pages).
bool PeepholePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name.rfind("link:", 0) != 0) return false;
    const int scene = std::atoi(name.c_str() + 5);
    for (const auto& [r, to] : links_) {
        if (to != scene) continue;
        x = dest_.left + (r.left + r.right) / 2;
        y = dest_.top + (r.top + r.bottom) / 2;
        return true;
    }
    return false;
}

void BombPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
}

bool BombPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "wire:N", wire N's place; "next", the next wire of the record's order not yet cut.
bool BombPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const Rect* r = nullptr;
    if (name == "next") {
        for (uint8_t w : order_) {
            if (w < wireDests_.size() && !cut_[w]) { r = &wireDests_[w]; break; }
        }
    } else if (int i = 0; numberAfter(name, "wire:", i) && i >= 0 && size_t(i) < wireDests_.size()) {
        r = &wireDests_[size_t(i)];
    }
    return middlePoint(r, x, y);
}

void SoundMatchPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool SoundMatchPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is, while the board waits, the match button of the sound last heard (one not matched yet whose
// value is the sound's), or else the sound button of the first item not matched yet.
bool SoundMatchPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name == "exit") return middlePoint(exitSpot_, x, y);
    if (name != "next" || state != State::Run || stage_ != Stage::Open) return false;
    if (heard_) {
        for (const Item& it : items_) {
            if (!it.matched && it.value == remembered_) return middlePoint(it.matchDest, x, y);
        }
    }
    for (const Item& it : items_) {
        if (!it.matched) return middlePoint(it.soundDest, x, y);
    }
    return false;
}

}  // namespace
}  // namespace krol::game
