// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_movies.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void Movie::facts(std::vector<Fact>& out) const {
    if (hasSceneChange_) {
        if (change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
    }
    if (startFlag_.label != kNoFlag) out.push_back({'f', startFlag_.label, startFlag_.value, ""});
    for (const FrameFlag& f : frameFlags_) {
        if (f.flag.label != kNoFlag) out.push_back({'f', f.flag.label, f.flag.value, ""});
    }
    // (Games 1 to 9 and V01: the flags set as the film ends.)
    for (const Flag& f : endFlags_) out.push_back({'f', f.label, f.value, ""});
}

// (For planning: a click on one of the film's places sets the flag the place names, by its number in the
// record's own list. Each place's flag is labeled apart: which place is clicked is the player's choice, and a
// click on one may lead away before another is.)
void InteractiveVideo::facts(std::vector<Fact>& out) const {
    std::set<int16_t> seen;
    const auto add = [&](int16_t which) {
        if (which < 0 || size_t(which) >= flags_.size() || flags_[size_t(which)].first == kNoFlag || !seen.insert(which).second) return;
        out.push_back({'f', flags_[size_t(which)].first, flags_[size_t(which)].second, "place" + std::to_string(which)});
    };
    for (const Frame& f : frames_) {
        if (f.hasWhole) add(f.wholeFlag);
        for (const Place& p : f.places) add(p.flag);
    }
}

std::string InteractiveVideo::testText(const std::string& name) const {
    if (name != "interactive-video") return "";
    return !attached_ ? "waiting" : !now_ ? "no place" : now_->hasWhole ? "place and miss" : "place";
}

bool InteractiveVideo::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // "@iv:film": the film's middle, for as long as the film this record belongs to is showing (whether or not
    // the frame now showing has a place on it).
    if (name == "iv:film") {
        if (!attached_) return false;
        middlePoint(clipArea_, x, y);
        return true;
    }
    // "@iv:sets:" and a flag's number: the film's middle, if some place of the film (on whatever frame) sets
    // that flag and the film is showing.
    if (int wanted = 0; numberAfter(name, "iv:sets:", wanted)) {
        if (!attached_) return false;
        bool sets = false;
        const auto names = [&](int16_t which) {
            return which >= 0 && size_t(which) < flags_.size() && flags_[size_t(which)].first == wanted;
        };
        for (const Frame& f : frames_) {
            sets = sets || (f.hasWhole && names(f.wholeFlag));
            for (const Place& p : f.places) sets = sets || names(p.flag);
        }
        middlePoint(clipArea_, x, y);
        return sets;
    }
    // "@iv:flag:" and a flag's number: a point which, clicked on the frame showing, sets that flag (the middle of
    // a place that names it, or a point of the clip outside every place if the clip as a whole names it).
    if (int wanted = 0; numberAfter(name, "iv:flag:", wanted)) {
        if (!attached_ || !now_) return false;
        const auto names = [&](int16_t which) {
            return which >= 0 && size_t(which) < flags_.size() && flags_[size_t(which)].first == wanted;
        };
        for (const Place& p : now_->places) {
            if (!names(p.flag)) continue;
            const Rect at = moved(p.area);
            middlePoint(at, x, y);
            return true;
        }
        if (!now_->hasWhole || !names(now_->wholeFlag)) return false;
        for (y = clipArea_.top + 2; y < clipArea_.bottom; y += 8) {
            for (x = clipArea_.left + 2; x < clipArea_.right; x += 8) {
                bool inPlace = false;
                for (const Place& p : now_->places) inPlace = inPlace || moved(p.area).contains(x, y);
                if (!inPlace) return true;
            }
        }
        return false;
    }
    // "@iv:place": the middle of the place on the frame showing; "@iv:miss": a point of the clip outside it.
    if (!now_ || now_->places.empty()) return false;
    const Rect place = moved(now_->places.front().area);
    if (name == "iv:place") {
        middlePoint(place, x, y);
        return true;
    }
    if (name != "iv:miss" || !now_->hasWhole) return false;
    for (y = clipArea_.top + 2; y < clipArea_.bottom; y += 8) {
        for (x = clipArea_.left + 2; x < clipArea_.right; x += 8) {
            if (!place.contains(x, y)) return true;
        }
    }
    return false;
}

void InteractiveMovie::facts(std::vector<Fact>& out) const {
    Movie::facts(out);
    places_.facts(out);
}

std::string InteractiveMovie::testText(const std::string& name) const { return places_.testText(name); }

bool InteractiveMovie::testPoint(const std::string& name, int32_t& x, int32_t& y) const { return places_.testPoint(name, x, y); }

// (For surveys: where the clip is drawn, over all its frames.)
void SecondaryVideo::places(std::vector<Place>& out) const {
    Rect all;
    bool any = false;
    for (const Placement& p : placements_) {
        if (p.dest.width() <= 0 || p.dest.height() <= 0) continue;
        all = any ? Rect{std::min(all.left, p.dest.left), std::min(all.top, p.dest.top), std::max(all.right, p.dest.right),
                         std::max(all.bottom, p.dest.bottom)}
                  : p.dest;
        any = true;
    }
    if (any) out.push_back({-1, all, cursor});
}

// (For planning: a click on the character leads to its scene, and frames of the clip set their flags.)
void SecondaryVideo::facts(std::vector<Fact>& out) const {
    if (change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
    for (const FrameFlag& f : frameFlags_) {
        if (f.flag.label != kNoFlag) out.push_back({'f', f.flag.label, f.flag.value, ""});
    }
}

std::string SecondaryVideo::testText(const std::string& name) const {
    if (name != "idle-clip") return "";
    return part_ == Part::Loop ? "loop" : part_ == Part::Hover ? "hover" : part_ == Part::Back ? "back" : "end";
}

bool SecondaryVideo::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name != "idle-clip" || !hasHotspot) return false;
    middlePoint(hotspot, x, y);
    return true;
}

void RandomMovie::facts(std::vector<Fact>& out) const {
    if (talkable()) out.push_back({'s', talk_.scene, 1, ""});
    // (For planning: a clip's flag is had while that clip plays, game 18.)
    for (const Clip& c : clips_) {
        if (c.flag >= 0) out.push_back({'f', c.flag, 1, ""});
    }
}

void RandomMovie::places(std::vector<Place>& out) const {
    if (!talkable()) return;
    for (const Placement& p : placements_) out.push_back({int32_t(p.frame), p.dest, cursor});
}

std::string RandomMovie::testText(const std::string& name) const {
    if (name != "random-movie" || clips_.empty()) return "";
    return clips_[now_].name + (held_ ? " held" : phase_ == Phase::Resting ? " resting" : " playing");
}

void RandomMovieControl::facts(std::vector<Fact>& out) const {
    if (change_.scene != kNoChange && change_.scene != kNoScene) out.push_back({'s', change_.scene, 1, ""});
    if (flag_.label != kNoFlag) out.push_back({'f', flag_.label, flag_.value, ""});
}

}  // namespace
}  // namespace krol::game
