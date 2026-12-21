// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/locks.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void SafeDialPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool SafeDialPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is where a plain way of solving would click now (the arrow if the position showing is
// the next of the answer still to be entered, else the area that steps up); "reset" is the reset button.
bool SafeDialPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    const Rect* r = nullptr;
    if (name == "reset") {
        r = &resetPlace_;
    } else if (name == "next" && state == State::Run && stage_ != Stage::Solved) {
        // How much of the answer the entries so far end with.
        size_t have = std::min(entered_.size(), answer_.size());
        for (; have > 0; --have) {
            if (std::equal(entered_.end() - long(have), entered_.end(), answer_.begin())) break;
        }
        if (have >= answer_.size()) return false;
        // (A dial that does not wrap is turned back down to a lower position.)
        const int32_t want = int32_t(answer_[have]);
        r = want == position_ ? &arrowPlace_ : (!wraps_ && want < position_) ? &downArea_ : &upArea_;
    }
    if (!r) return false;
    middlePoint(*r, x, y);
    return true;
}

void OverrideLockPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool OverrideLockPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is the next button of the order (the puzzle's own, as a player who has found it would press).
bool OverrideLockPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const Rect* r = nullptr;
    if (name == "exit") r = &exitSpot_;
    else if (name == "next" && state == State::Run && !isSolved_ && pressedAtMs_ == 0 && pressed_.size() < order_.size()) r = &hotspots_[order_[pressed_.size()]];
    return middlePoint(r, x, y);
}

void RotatingLockPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, countedDials_ ? (exits_.empty() ? Outcome{} : exits_[0].outcome) : exit_);
    // (Game 16: the lock opens only while its flag holds, which the plan must see to first.)
    const std::string when = countedDials_ && needed_.label != kNoFlag
                                 ? "2:" + std::to_string(needed_.label) + ":" + std::to_string(int(needed_.value))
                                 : std::string();
    outcomeFacts(out, solved_, when);
}

bool RotatingLockPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    if (countedDials_ && !e.flag(needed_.label, needed_.value)) return false;
    solved_.apply(e);
    finish();
    return true;
}

// For tests: "next" is the area above the first dial not yet showing its answer; "exit" the way out.
bool RotatingLockPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const Rect* r = nullptr;
    if (name == "exit") {
        r = countedDials_ ? (exits_.empty() ? nullptr : &exits_[0].area) : &exitSpot_;
    } else if (name == "next" && state == State::Run && !isSolved_) {
        for (const Dial& d : dials_) {
            if (d.showing != d.answer) {
                r = &d.up;
                break;
            }
        }
    }
    return middlePoint(r, x, y);
}

void TwoDialPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    for (const Setting& one : settings_) {
        if (one.scene != kNoScene) out.push_back({'s', one.scene, 1, one.flag.label == kNoFlag ? "" : "f" + std::to_string(one.flag.label) + "=" + std::to_string(int(one.flag.value))});
    }
    // (The solved outcome's own flag, set with the setting's scene.)
    if (!settings_.empty()) flagFact(out, solved_.flag);
}

// For tests: the text "dials" is where the two dials stand and, after a bar, every setting as its two
// places and the scene it leads to.
std::string TwoDialPuzzle::testText(const std::string& name) const {
    if (name != "dials") return {};
    std::string out = std::to_string(dials_[0].at) + "," + std::to_string(dials_[1].at) + " of " + std::to_string(dials_[0].positions) + "," +
                      std::to_string(dials_[1].positions) + " |";
    for (const Setting& one : settings_) {
        if (one.scene != kNoScene) out += " " + std::to_string(one.at[0]) + "," + std::to_string(one.at[1]) + ">" + std::to_string(one.scene);
    }
    return out;
}

// For tests: "next" is the dial to click to work toward the first setting that is good now.
bool TwoDialPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    // ("for:" and a scene's number: the dial to click to work toward the setting that leads to that scene,
    // if that setting is good now.)
    if (int asked = 0; numberAfter(name, "for:", asked) && state == State::Run && found_ < 0) {
        const int scene = asked;
        for (const Setting& one : settings_) {
            if (int(one.scene) != scene) continue;
            // (The shortest run of clicks to it on which the dials never stand on another setting: resting
            // on one, even in passing, would be taken for that one. Worked out over every pair of places.)
            const uint16_t p0 = dials_[0].positions, p1 = dials_[1].positions;
            if (p0 == 0 || p1 == 0 || p0 > kMost || p1 > kMost) continue;
            const auto stepped = [&](size_t d, uint16_t at) {
                return uint16_t((at + (dials_[d].clockwise ? dials_[d].positions - 1 : 1)) % dials_[d].positions);
            };
            const auto taken = [&](uint16_t a0, uint16_t a1) {
                for (const Setting& another : settings_) {
                    if (&another != &one && another.scene != kNoScene && another.at[0] == a0 && another.at[1] == a1) return true;
                }
                return false;
            };
            std::array<int, kMost * kMost> first;
            first.fill(-1);
            std::vector<std::pair<uint16_t, uint16_t>> open{{dials_[0].at, dials_[1].at}};
            first[size_t(dials_[0].at) * kMost + dials_[1].at] = 2;
            int pick = -1;
            for (size_t at = 0; at < open.size() && pick < 0; ++at) {
                const auto [a0, a1] = open[at];
                const int came = first[size_t(a0) * kMost + a1];
                for (size_t d = 0; d < 2; ++d) {
                    const uint16_t n0 = d == 0 ? stepped(0, a0) : a0, n1 = d == 1 ? stepped(1, a1) : a1;
                    if (first[size_t(n0) * kMost + n1] >= 0 || taken(n0, n1)) continue;
                    first[size_t(n0) * kMost + n1] = came == 2 ? int(d) : came;
                    if (n0 == one.at[0] && n1 == one.at[1]) {
                        pick = first[size_t(n0) * kMost + n1];
                        break;
                    }
                    open.emplace_back(n0, n1);
                }
            }
            if (pick < 0) continue;
            middlePoint(dials_[size_t(pick)].area, x, y);
            return true;
        }
        return false;
    }
    if (name != "next" || state != State::Run || found_ >= 0 || wanted_ < 0) return false;
    for (size_t d = 0; d < 2; ++d) {
        if (dials_[d].at == settings_[size_t(wanted_)].at[d]) continue;
        middlePoint(dials_[d].area, x, y);
        return true;
    }
    return false;
}

void MultiDialSafePuzzle::facts(std::vector<Fact>& out) const {
    for (const Answer& a : answers_) {
        // (Each under the flag condition its answer holds only with, as "f" and the flag and the value.)
        const std::string when = a.needed.label != kNoFlag ? "f" + std::to_string(a.needed.label) + "=" + std::to_string(a.needed.value) : "";
        outcomeFacts(out, a.outcome, when);
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: the first answer whose condition holds given, as the set button gives it once the dials show it.
bool MultiDialSafePuzzle::testSolve(Engine& e) {
    if (state != State::Run || ending_) return false;
    for (const Answer& a : answers_) {
        if (!holds(e, a.needed)) continue;
        for (const auto& [dial, places] : a.places) {
            Dial* d = const_cast<Dial*>(find(dial));
            if (!d) continue;
            d->entries = places;
            if (!places.empty()) d->at = size_t(std::max(0, std::atoi(places.back().c_str())));
        }
        if (a.outcome.flag.label != kNoFlag) e.setFlag(a.outcome.flag);
        a.outcome.sound.play(e);
        ending_ = &a;
        handOverEnding(e, a.outcome.change, a.outcome.sound);
        return true;
    }
    return false;
}

// For tests and the self-play aid: "next" is the next click toward the first answer whose condition holds (a
// dial stepped to that answer's next place, or the button); "exit" and "exit:N" the ways out. The text "dials" is
// each dial's place.
bool MultiDialSafePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    const Rect* r = nullptr;
    if (name == "next" && engine_) {
        r = nextClick(*engine_);
    } else {
        r = wayOutNamed(name, exits_);
    }
    return middlePoint(r, x, y);
}

std::string MultiDialSafePuzzle::testText(const std::string& name) const {
    if (name != "dials") return "";
    std::string out;
    for (const Dial& d : dials_) out += (out.empty() ? "" : " ") + d.name + "=" + std::to_string(d.at);
    return out;
}

// The next click toward the first answer whose condition holds: the places entered so far that begin it are
// kept to, and the dials stepped to its next place, the button pressed once every dial is there.
const Rect* MultiDialSafePuzzle::nextClick(const Engine& e) const {
    for (const Answer& a : answers_) {
        if (!holds(e, a.needed)) continue;
        size_t done = entries_;
        for (; done > 0; --done) {
            bool begins = true;
            for (const auto& [dial, places] : a.places) {
                const Dial* d = find(dial);
                if (!d || d->entries.size() < done) {
                    begins = false;
                    break;
                }
                for (size_t i = 0; i < done && begins; ++i) begins = d->entries[d->entries.size() - done + i] == places[i];
            }
            if (begins) break;
        }
        if (done >= entries_) return &button_;
        for (const auto& [dial, places] : a.places) {
            const Dial* d = find(dial);
            if (!d || done >= places.size()) continue;
            const size_t want = size_t(std::max(0, std::atoi(places[done].c_str())));
            if (d->at == want) continue;
            const size_t count = d->pictures.size();
            const size_t ahead = (want + count - d->at) % std::max<size_t>(count, 1);
            const bool on = d->wraps ? ahead <= count / 2 : want > d->at;
            return on ? &d->on : &d->back;
        }
        return &button_;
    }
    return nullptr;
}

void LeverOverrideLock::facts(std::vector<Fact>& out) const {
    solved_.facts(out);
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests and the self-play aid: "next" is the lever next in the order (once all are at
// rest); "exit" the way out.
bool LeverOverrideLock::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    const Rect* r = nullptr;
    if (name == "next" && clicks_ < order_.size() && mistake_ < 0 && order_[clicks_] < hotspots_.size()) r = &hotspots_[order_[clicks_]];
    else if (name == "exit" && !exits_.empty()) r = &exits_[0].area;
    if (!r) return false;
    middlePoint(*r, x, y);
    return true;
}

bool LeverOverrideLock::testSolve(Engine& e) { return solveWith(e, solved_); }

void LeverPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

// For tests and the self-play aid: "next" is the lever whose click begins a shortest way to the right setting (each
// lever's place and way as tap moves them, a lever free only as tap allows); "exit" the way out.
bool LeverPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || stage_ != Stage::Open) return false;
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return true;
    }
    if (name != "next") return false;
    // (A setting: each lever's place 0 to 3 in two bits and whether it goes up in a third.)
    const auto code = [](const std::array<int, 3>& place, const std::array<bool, 3>& up) {
        int c = 0;
        for (size_t i = 0; i < 3; ++i) c |= (place[i] & 3) << (3 * i) | (up[i] ? 4 : 0) << (3 * i);
        return c;
    };
    const auto click = [](std::array<int, 3>& place, std::array<bool, 3>& up, size_t i) {
        const bool free = i == 0 || (i == 1 && place[0] == 1) || (i == 2 && place[0] == 2);
        if (!free) return false;
        if (up[i]) {
            if (++place[i] == 4) {
                place[i] = 2;
                up[i] = false;
            }
        } else if (place[i]-- == 0) {
            place[i] = 1;
            up[i] = true;
        }
        return true;
    };
    std::map<int, int> firstLever;  // (each setting reached: the lever clicked first on the way to it)
    std::deque<std::pair<std::array<int, 3>, std::array<bool, 3>>> todo{{place_, up_}};
    firstLever[code(place_, up_)] = -1;
    while (!todo.empty()) {
        auto [place, up] = todo.front();
        todo.pop_front();
        const int first = firstLever[code(place, up)];
        if (place[0] == correct_[0] && place[1] == correct_[1] && place[2] == correct_[2]) {
            if (first < 0) return false;
            middlePoint(dests_[size_t(first)], x, y);
            return true;
        }
        for (size_t i = 0; i < 3; ++i) {
            auto p = place;
            auto u = up;
            if (!click(p, u, i) || firstLever.count(code(p, u)) != 0) continue;
            firstLever[code(p, u)] = first < 0 ? int(i) : first;
            todo.push_back({p, u});
        }
    }
    return false;
}

bool LeverPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

void OrderingPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool OrderingPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

bool OrderingPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    // ("next": the key to press now. In order: the key after as much of the right run as the keys last
    // pressed already make; a key that stays down and is wrong is first pressed again, to take it back. In
    // any order: a right key not yet pressed, after taking back a wrong one.)
    if (name == "next" && state == State::Run && stage_ == Stage::Open && !correct_.empty()) {
        int key = -1;
        if (kind_ == kOrderItems) {
            // (The order-items form numbers its items from 1 and takes no item back: a press that stays down is
            // undone only when a full wrong entry lets every item up. While what is entered still begins the answer,
            // its next item; otherwise any item still up, to fill the entry.)
            if (pendingItem_ >= 0) return false;
            size_t made = std::min(entered_.size(), correct_.size() - 1);
            for (; made > 0; --made) {
                if (std::equal(entered_.end() - std::ptrdiff_t(made), entered_.end(), correct_.begin())) break;
            }
            const bool onTrack = !staysDown_ || made == size_t(orderPresses_);
            const auto up = [&](size_t i) { return i < itemState_.size() && (itemState_[i] == 0 || itemState_[i] == 2); };
            if (onTrack && correct_[made] >= 1 && up(size_t(correct_[made] - 1))) {
                key = int(correct_[made]) - 1;
            } else {
                for (size_t i = 0; key < 0 && i < itemState_.size(); ++i) {
                    if (up(i)) key = int(i);
                }
            }
            if (key < 0 || size_t(key) >= spots_.size()) return false;
            middlePoint(spots_[size_t(key)], x, y);
            return true;
        }
        // (A keypad with an Enter button: once the entry is judged right, Enter.)
        if (isKeypad() && needsEnter_ && right_ && !enterDest_.empty()) {
            middlePoint(enterDest_, x, y);
            return true;
        }
        if (inOrder_) {
            size_t made = std::min(entered_.size(), correct_.size() - 1);
            for (;; --made) {
                if (std::equal(entered_.end() - std::ptrdiff_t(made), entered_.end(), correct_.begin())) break;
                if (made == 0) break;
            }
            if (staysDown_ && made != entered_.size() && !entered_.empty()) key = int(entered_.back());
            else key = int(correct_[made]);
        } else {
            for (uint16_t pressed : entered_) {
                if (std::find(correct_.begin(), correct_.end(), pressed) == correct_.end()) key = int(entered_.back());
            }
            for (size_t i = 0; key < 0 && i < correct_.size(); ++i) {
                if (std::find(entered_.begin(), entered_.end(), correct_[i]) == entered_.end()) key = int(correct_[i]);
            }
        }
        if (key < 0 || size_t(key) >= spots_.size()) return false;
        middlePoint(spots_[size_t(key)], x, y);
        return true;
    }
    return false;
}

void SpigotPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool SpigotPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next", while the spigots stand still, the first spigot whose letter is wrong: its release button once it
// has been pulled, else the spigot (one pull and a release turns a letter on by a pull's steps); "exit" the way out.
bool SpigotPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || stage_ != Stage::Open) return false;
    if (name == "exit") return middlePoint(&exitSpot_, x, y);
    if (name != "next") return false;
    for (size_t i = 0; i < spigots_; ++i) {
        if (letter_[i] == correct_[i]) continue;
        return middlePoint(pulls_[i] > 0 ? &releaseSpot_[i] : &pullSpot_[i], x, y);
    }
    return false;
}

}  // namespace
}  // namespace krol::game
