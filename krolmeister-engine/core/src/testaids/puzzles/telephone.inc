// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/telephone.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void Telephone::facts(std::vector<Fact>& out) const {
    for (const Call& c : calls_) {
        std::string dial = "dial:";
        for (uint8_t d : c.number) {
            if (d == kStar) break;
            dial.push_back(char('0' + d));
        }
        outcomeFacts(out, c.outcome, dial);
    }
    exitFacts(out, exit_);
}

bool Telephone::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("key:N": the middle of key N; "exit": the middle of the way out.)
    const Rect* r = nullptr;
    if (name == "exit") r = &exitSpot_;
    if (int asked = 0; numberAfter(name, "key:", asked)) {
        const size_t k = size_t(asked);
        if (k < keySpot_.size()) r = &keySpot_[k];
    }
    return middlePoint(r, x, y);
}

// For tests: "numbers", the numbers this telephone can call, each as its digits, one after another with spaces
// between; "line", what the line is doing.
std::string Telephone::testText(const std::string& name) const {
    if (name == "line") {
        static const char* const kLines[] = {"waiting", "key", "ringing", "call", "bad-number", "hang-up"};
        return kLines[int(line_)];
    }
    if (name != "numbers") return "";
    std::string out;
    for (const Call& c : calls_) {
        if (!out.empty()) out.push_back(' ');
        for (uint8_t d : c.number) {
            if (d == kStar) break;
            out.push_back(char('0' + d));
        }
    }
    return out;
}

void TimeoutTelephone::facts(std::vector<Fact>& out) const {
    for (const Number& n : numbers_) {
        const std::string why = "dial:" + n.digits;
        outcomeFacts(out, n.to, why);
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: "key:C" is the key that dials C; "exit", "exit:N" the Nth way out.
bool TimeoutTelephone::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    const Rect* r = nullptr;
    if (name.rfind("key:", 0) == 0 && name.size() == 5) {
        for (const Key& k : keys_) {
            if (k.character == name[4]) r = &k.place;
        }
    } else {
        r = wayOutNamed(name, exits_);
    }
    return middlePoint(r, x, y);
}

std::string TimeoutTelephone::testText(const std::string& name) const { return name == "dialed" ? dialed_ : ""; }

// Each entry's outcome comes of dialing its digits and then send ("s").
void SendKeyPhonePuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    for (const Entry& en : entries_) {
        std::string dial = "dial:";
        for (uint8_t d : en.digits) {
            if (d > 9) break;
            dial.push_back(char('0' + d));
        }
        outcomeFacts(out, en.outcome, dial + "s");
    }
}

// For tests: "key:D", the key of digit D, and "key:s", the send key, while a key may be pressed (none while a key's
// sound is heard out or a call goes on); "exit", the way out.
bool SendKeyPhonePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    if (name == "exit") return middlePoint(&exitSpot_, x, y);
    if (name.size() != 5 || name.rfind("key:", 0) != 0 || stage_ > Stage::Keys || keyCycle_ != 0) return false;
    const char c = name[4];
    const size_t k = c == 's' ? size_t(sendKey_) : c >= '0' && c <= '9' ? size_t(c - '0') : size_t(keys_);
    if (k >= keys_ || !live(k)) return false;
    return middlePoint(&keySpot_[k], x, y);
}

// For tests: "busy", "1" while no key may be pressed; "dialed", the digits in.
std::string SendKeyPhonePuzzle::testText(const std::string& name) const {
    if (name == "busy") return state == State::Run && (stage_ > Stage::Keys || keyCycle_ != 0) ? "1" : "";
    if (name != "dialed") return "";
    std::string out;
    for (size_t i = 0; i < count_ && i < dialed_.size(); ++i) out.push_back(char('0' + dialed_[i]));
    return out;
}

}  // namespace
}  // namespace krol::game
