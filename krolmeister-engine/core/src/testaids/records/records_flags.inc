// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_flags.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void EventFlags::facts(std::vector<Fact>& out) const {
    for (const Flag& f : flags_) {
        if (f.label != kNoFlag) out.push_back({'f', f.label, f.value, ""});
    }
}

void EventFlagsHotspot::places(std::vector<Place>& out) const {
    for (const Hotspot& h : hotspots_) out.push_back({int32_t(h.frame), h.area, cursor});
}

// (For planning: a table-index setter may also set its entry-right and all-right flags.)
void EventFlagsHotspot::facts(std::vector<Fact>& out) const {
    EventFlags::facts(out);
    if (!tableIndex_) return;
    if (entryRight_ != kNoFlag) out.push_back({'f', entryRight_, 1, ""});
    if (allRight_ != kNoFlag) out.push_back({'f', allRight_, 1, ""});
}

// (For planning: a value raised by so much ("v" and the value's number, the amount), or set to it ("set").)
void SetValue::facts(std::vector<Fact>& out) const { out.push_back({'v', index_, value_, set_ ? "set" : ""}); }

// (For planning: the flag it sets, with its test as a condition when the test is against one number given
// outright: "v32>=9" and the like. Other tests are left unsaid.)
void ValueTest::facts(std::vector<Fact>& out) const {
    std::string when;
    static const char* const ops[] = {"==", "<", ">", ">=", "<=", "==", ">=", "<="};
    // (One number written: the other four are the game's "none" (0xFF in the later games).)
    const auto none = [&](uint8_t o) { return o == 0xFF || o == none_; };
    const bool one = std::count_if(others_.begin() + 1, others_.end(), none) == 4 && !none(others_[0]);
    if (index_ == 0xFF && (kind_ == 2 || kind_ == 3)) {
        // (Game 16: the day (-1) tested against values or numbers, as game 16's housekeeping, "the day after
        // the one last kept": "day:" with the test, the kind and the five others, for the drive to wait for.)
        when = "day:" + std::to_string(condition_) + ":" + std::to_string(kind_);
        for (uint8_t o : others_) when += ":" + std::to_string(o);
    } else if (kind_ == 3 && condition_ < 8 && one && !(condition_ >= 5)) {
        when = "v" + std::to_string(index_) + ops[condition_] + std::to_string(others_[0]);
    }
    out.push_back({'f', flag_, 1, when});
}

void DifficultyLevel::facts(std::vector<Fact>& out) const {
    if (flag_.label != kNoFlag) out.push_back({'f', flag_.label, flag_.value, ""});
}

void RandomFlag::facts(std::vector<Fact>& out) const {
    // (Which choice comes is chance: each apart, labeled, when there is more than one.)
    for (size_t i = 0; i < choices_.size(); ++i) {
        const Choice& c = choices_[i];
        if (c.flag.label == kNoFlag) continue;
        out.push_back({'f', c.flag.label, c.flag.value, choices_.size() > 1 ? "chance" + std::to_string(i) : ""});
    }
}

}  // namespace
}  // namespace krol::game
