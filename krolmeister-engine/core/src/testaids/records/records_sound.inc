// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_sound.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void PlaySound::facts(std::vector<Fact>& out) const {
    // (After a later sound that repeats until stopped, the scene comes only when something else
    // stops it: apart, labeled.)
    const bool loopEnd = kind_ == kNameList && !immediate_ && sound_.loops == 0;
    if (change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, loopEnd ? "loopend" : ""});
    for (const Flag& f : flags_) {
        if (f.label != kNoFlag) out.push_back({'f', f.label, f.value, ""});
    }
}

void JoinedSound::facts(std::vector<Fact>& out) const {
    if (change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
    for (const Flag& f : flags_) {
        if (f.label != kNoFlag) out.push_back({'f', f.label, f.value, ""});
    }
    for (const Group& g : groups_) {
        for (const Flag& f : g.flags) {
            if (f.label != kNoFlag) out.push_back({'f', f.label, f.value, ""});
        }
    }
}

void StopSound::facts(std::vector<Fact>& out) const {
    if (change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
    if (flag_.label != kNoFlag) out.push_back({'f', flag_.label, flag_.value, ""});
}

void FullSound::facts(std::vector<Fact>& out) const {
    if (change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
    if (flag_.label != kNoFlag) out.push_back({'f', flag_.label, flag_.value, ""});
}

void FullSound::places(std::vector<Place>& out) const {
    for (const Hotspot& h : hotspots_) out.push_back({int32_t(h.frame), h.area, cursor});
}

}  // namespace
}  // namespace krol::game
