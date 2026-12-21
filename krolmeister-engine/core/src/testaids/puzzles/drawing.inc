// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/drawing.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void DotConnectPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool DotConnectPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next", the dot to click next along the path.
bool DotConnectPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    if (name != "next" || state != State::Run || stage_ != Stage::Play) return false;
    int32_t dot = -1;
    if (end_ < 0) dot = path_[0].first;
    else if (!lines_.empty() && lines_.size() < kPath && lines_[0].first == path_[0].first) dot = path_[lines_.size()].second;
    else if (lines_.empty()) dot = end_ == path_[0].first ? path_[0].second : end_;
    else dot = end_;
    if (dot < 0 || dot >= kDots) return false;
    const Rect c = centerOf(dotAt_[size_t(dot)]);
    x = c.left;
    y = c.top;
    return true;
}

void PaintPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
    for (const WayOut& w : ways_) {
        exitFacts(out, w);
    }
    // (game 15: each color's flag, set by painting any region with it.)
    for (const Color& c : colors_) {
        if (c.flag != kNoFlag) out.push_back({'f', c.flag, 1, ""});
    }
}

bool PaintPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    e.setFlag(solved_.flag);
    if (solved_.change.scene != kNoScene) e.changeScene(solved_.change);
    finish();
    return true;
}

// For tests: "next", the swatch of a color still wanted (when another, or none, is held) or the middle of a
// region of the held color still to paint.
bool PaintPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (wayNamed(ways_, name, x, y)) return true;
    // (Game 15, "forflag:N": toward the color whose flag is N on some region: its swatch, then a region still free.
    // None once the color is on one.)
    if (int asked = 0; numberAfter(name, "forflag:", asked) && state == State::Run) {
        const int16_t want = int16_t(asked);
        for (size_t c = 0; c < colors_.size(); ++c) {
            if (colors_[c].flag != want) continue;
            if (std::any_of(regions_.begin(), regions_.end(), [&](const Region& r) { return r.now == int16_t(c + 1); })) return false;
            if (held_ != int(c)) {
                middlePoint(colors_[c].swatch, x, y);
                return true;
            }
            for (size_t i = 0; i < regions_.size(); ++i) {
                const Region& r = regions_[i];
                if (!r.shapePicture || (paintOnce_ && r.now > 0)) continue;
                for (int32_t py = 0; py < r.shapePicture->height; ++py) {
                    for (int32_t px = 0; px < r.shapePicture->width; ++px) {
                        if ((r.shapePicture->pixels[size_t(py) * size_t(r.shapePicture->width) + size_t(px)] >> 24) == 0) continue;
                        if (regionAtNoEngine(r.at.left + px, r.at.top + py) != int(i)) continue;
                        x = r.at.left + px;
                        y = r.at.top + py;
                        return true;
                    }
                }
            }
            return false;
        }
        return false;
    }
    if (name != "next" || state != State::Run) return false;
    for (const Region& r : regions_) {
        if (r.now == r.want || r.want <= 0) continue;
        const size_t c = size_t(r.want - 1);
        if (c >= colors_.size()) continue;
        if (held_ != int(c)) {
            middlePoint(colors_[c].swatch, x, y);
            return true;
        }
        if (!r.shapePicture) return false;
        // A point inside the region's shape.
        for (int32_t py = 0; py < r.shapePicture->height; ++py) {
            for (int32_t px = 0; px < r.shapePicture->width; ++px) {
                if ((r.shapePicture->pixels[size_t(py) * size_t(r.shapePicture->width) + size_t(px)] >> 24) == 0) continue;
                x = r.at.left + px;
                y = r.at.top + py;
                if (regionAtNoEngine(x, y) == &r - regions_.data()) return true;
            }
        }
    }
    return false;
}

void TintPaintPuzzle::facts(std::vector<Fact>& out) const {
    solved_.facts(out);
    for (const Color& c : colors_) {
        if (c.flag != kNoFlag) out.push_back({'f', c.flag, 1, ""});
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests and the self-play aid: "next" is the next click toward the board right (the swatch of the color the
// next wrong area wants, or that area); "exit" the way out. The text "board" is each area's color.
bool TintPaintPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    Rect r;
    if (name == "next") {
        for (const Area& a : areas_) {
            if (a.current == a.right || a.right < 0 || size_t(a.right) >= colors_.size()) continue;
            r = held_ == a.right ? a.place : colors_[size_t(a.right)].swatch;
            break;
        }
    } else if (name == "exit" && !exits_.empty()) {
        r = exits_[0].area;
    }
    if (r.empty()) return false;
    middlePoint(r, x, y);
    return true;
}

std::string TintPaintPuzzle::testText(const std::string& name) const {
    if (name != "board") return "";
    std::string out;
    for (const Area& a : areas_) out += (out.empty() ? "" : " ") + std::to_string(a.current);
    return out;
}

bool TintPaintPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    for (Area& a : areas_) {
        if (a.right >= 0) a.current = a.right;
    }
    keep(e);
    solved_.apply(e);
    finish();
    return true;
}

}  // namespace
}  // namespace krol::game
