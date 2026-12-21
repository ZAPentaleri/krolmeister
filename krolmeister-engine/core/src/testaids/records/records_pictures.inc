// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_pictures.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void MultiframeOverlay::facts(std::vector<Fact>& out) const {
    if (randomColor_ && pickFlag_ != kNoFlag) out.push_back({'f', pickFlag_, 1, ""});
    if (showItem_) out.push_back({'i', item_, 1, ""});
}

void MultiframeOverlay::places(std::vector<Place>& out) const {
    if (!showItem_) return;
    for (const Blit& b : blits_) out.push_back({int32_t(b.frame), b.dest, cursor});
}

void RolloverOverlay::facts(std::vector<Fact>& out) const {
    if (change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
    if (clickFlag_.label != kNoFlag) out.push_back({'f', clickFlag_.label, clickFlag_.value, ""});
    if (overFlag_.label != kNoFlag) out.push_back({'f', overFlag_.label, overFlag_.value, ""});
}

// (For planning: run to its end, it sets its flag and may lead to a scene.)
void AnimatedOverlay::facts(std::vector<Fact>& out) const {
    if (hasSceneChange_ && change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
    if (flag_.label != kNoFlag) out.push_back({'f', flag_.label, flag_.value, ""});
}

// (For planning: clicked, or run to its end, it sets its flags and may lead to a scene.)
void Overlay::facts(std::vector<Fact>& out) const {
    if (hasSceneChange_ && change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
    for (const Flag& f : flags_) {
        if (f.label != kNoFlag) out.push_back({'f', f.label, f.value, ""});
    }
}

void Overlay::places(std::vector<Place>& out) const {
    for (const Placement& p : placements_) {
        if (p.hotspot) out.push_back({int32_t(p.frame), p.dest, cursor});
    }
}

void FadeOverlay::facts(std::vector<Fact>& out) const {
    if (flag_.label != kNoFlag) out.push_back({'f', flag_.label, flag_.value, ""});
}

}  // namespace
}  // namespace krol::game
