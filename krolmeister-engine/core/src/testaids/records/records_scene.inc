// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_scene.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void SceneChangeRecord::facts(std::vector<Fact>& out) const {
    if (change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
}

void BeginStream::facts(std::vector<Fact>& out) const {
    // (A numbered scene only: a named one is known by a number given it when first begun.)
    if (scene_.size() > 1 && (scene_[0] == 's' || scene_[0] == 'S') &&
        std::all_of(scene_.begin() + 1, scene_.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        out.push_back({'s', std::atoi(scene_.c_str() + 1), 1, ""});
    }
}

std::vector<std::pair<std::string, std::string>> BeginStream::namedScenes() const {
    if (scene_.empty() || ((scene_[0] == 's' || scene_[0] == 'S') && scene_.size() > 1 &&
                           std::all_of(scene_.begin() + 1, scene_.end(), [](char c) { return c >= '0' && c <= '9'; }))) {
        return {};
    }
    return {{scene_, ""}};
}

void EndStream::facts(std::vector<Fact>& out) const { out.push_back({'b', 0, 1, ""}); } // (back to the scene kept)

void WatchStream::facts(std::vector<Fact>& out) const {
    if (flag_.label != kNoFlag) out.push_back({'f', flag_.label, flag_.value, ""});
}

// (The single-place forms show their one place as every record does: Record::places.)
void PlaceSceneChange::places(std::vector<Place>& out) const {
    if (hotspots_.empty()) {
        Record::places(out);
        return;
    }
    for (const Hotspot& h : hotspots_) out.push_back({int32_t(h.frame), h.area, cursor});
}

void SceneChangeByParts::places(std::vector<Place>& out) const {
    for (const Hotspot& h : spots_) out.push_back({parts_ & kSpot ? -1 : int32_t(h.frame), h.area, cursor});
}

void SceneChangeByParts::facts(std::vector<Fact>& out) const {
    SceneChangeRecord::facts(out);
    for (const Flag& f : flags_) {
        if (f.label != kNoFlag) out.push_back({'f', f.label, f.value, ""});
    }
}

void ConditionSceneChange::places(std::vector<Place>& out) const {
    for (const Hotspot& h : hotspots_) out.push_back({int32_t(h.frame), h.area, cursor});
}

void ConditionSceneChange::facts(std::vector<Fact>& out) const {
    // (The first way is taken while the test holds: an item in hand (kind 3) or an item had (kind 2) says so; the
    // other way is given as it was, with no condition.)
    std::string first;
    if (kind_ == 3) {
        first = "h" + std::to_string(value_);
    } else if (kind_ == 2) {
        const bool had = form_ == kWays ? value_ != 0 : value_ == (form_ == kScenes ? 2 : 1);
        first = "i" + std::to_string(what_) + "=" + (had ? "1" : "0");
    }
    for (size_t i = 0; i < ways_.size(); ++i) {
        const Way& way = ways_[i];
        const std::string when = i == 0 ? first : "";
        if (way.change.scene != kNoScene) out.push_back({'s', way.change.scene, 1, when});
        if (way.flag.label != kNoFlag) out.push_back({'f', way.flag.label, way.flag.value, when});
    }
}

void ItemSceneChange::places(std::vector<Place>& out) const {
    for (const Hotspot& h : hotspots_) out.push_back({int32_t(h.frame), h.area, cursor});
}

void ItemSceneChange::facts(std::vector<Fact>& out) const {
    for (const auto& [item, change] : choices_) out.push_back({'s', change.scene, 1, "h" + std::to_string(item)});
    if (fallback_.scene != kNoScene) out.push_back({'s', fallback_.scene, 1, ""});
}

void ItemUseSceneChange::places(std::vector<Place>& out) const {
    for (const Hotspot& h : hotspots_) out.push_back({int32_t(h.frame), h.area, cursor});
}

void ItemUseSceneChange::facts(std::vector<Fact>& out) const {
    for (size_t i = 0; i + 1 < uses_.size(); ++i) {
        const std::string when = "h" + std::to_string(uses_[i].item);
        if (uses_[i].scene != kNoScene) out.push_back({'s', uses_[i].scene, 1, when});
        for (const Flag& f : uses_[i].flags) {
            if (f.label != kNoFlag) out.push_back({'f', f.label, f.value, when});
        }
    }
}

// (For planning: it leads back to the scene the game was in before this one was put over it.)
void PopScene::facts(std::vector<Fact>& out) const { out.push_back({'b', 0, 1, ""}); }

}  // namespace
}  // namespace krol::game
