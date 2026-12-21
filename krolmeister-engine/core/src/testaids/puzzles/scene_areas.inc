// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/scene_areas.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void ItemClickFlags::facts(std::vector<Fact>& out) const {
    for (const Flag* f : {&empty_, &other_}) {
        if (f->label != kNoFlag) out.push_back({'f', f->label, f->value, ""});
    }
    for (const auto& [item, f] : byItem_) {
        flagFact(out, f);
    }
}

bool ItemClickFlags::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "hotspot" || !engine_) return false;
    for (const Area& a : areas_) {
        if (a.frame != engine_->currentScene().frame) continue;
        middlePoint(a.area, x, y);
        return true;
    }
    return false;
}

void DragSurfacePuzzle::facts(std::vector<Fact>& out) const {
    for (const Zone& z : zones_) {
        if (z.leaves() && z.scene != kNoScene) out.push_back({'s', z.scene, 1, ""});
        if ((z.kind == Zone::kSetFlag || z.kind == Zone::kLeaveWithFlag) && z.sets.label != kNoFlag) {
            out.push_back({'f', z.sets.label, z.sets.value, ""});
        }
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: the first allowed zone that changes the scene fired, as a press over it would.
bool DragSurfacePuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    for (const Zone& z : zones_) {
        if ((z.kind != Zone::kLeaveOnButton && z.kind != Zone::kLeave) || z.scene == kNoScene || !allowed(z)) continue;
        z.sound.play(e);
        SceneChange to;
        to.scene = z.scene;
        e.changeScene(to);
        finish();
        return true;
    }
    return false;
}

// For tests and the self-play aid: "scene:N" is where the zone that leads to scene N lies on the screen, once
// it is in view; "drag:N" a point to drag from toward it while it is not (the test drags by the difference);
// "exit", "exit:N" the ways out. The text "view" is the part of the picture shown.
bool DragSurfacePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    // ("dragfrom:N" and "dragto:N": where to press, on no zone and no way out, and where to let go, so that one
    // drag moves the picture toward the zone that leads to scene N, as far as the view allows.)
    if (int scene = 0; numberAfter(name, "dragfrom:", scene) || numberAfter(name, "dragto:", scene)) {
        const bool to = name[4] == 't';
        for (const Zone& z : zones_) {
            if (!z.leaves() || z.scene != scene || !allowed(z)) continue;
            const int32_t zx = (z.area.left + z.area.right) / 2 - view_.left, zy = (z.area.top + z.area.bottom) / 2 - view_.top;
            const int32_t mx = (screen_.left + screen_.right) / 2, my = (screen_.top + screen_.bottom) / 2;
            const int32_t dx = std::clamp(mx - zx, -(screen_.width() / 2 - 2), screen_.width() / 2 - 2);
            const int32_t dy = std::clamp(my - zy, -(screen_.height() / 2 - 2), screen_.height() / 2 - 2);
            // (A place to press: the first, from the middle out, on no zone and no way out, from which the drag
            // stays on the view.)
            for (int32_t r = 0; r < std::max(screen_.width(), screen_.height()); r += 8) {
                for (int32_t ox : {-r, r}) {
                    for (int32_t oy : {-r, 0, r}) {
                        const int32_t px = mx + ox - dx / 2, py = my + oy - dy / 2;
                        if (!screen_.contains(px, py) || !screen_.contains(px + dx, py + dy) || overExit(px, py)) continue;
                        bool onZone = false;
                        for (const Zone& o : zones_) {
                            if (o.leaves() && allowed(o) && o.area.contains(px + view_.left, py + view_.top)) onZone = true;
                        }
                        if (onZone) continue;
                        x = to ? px + dx : px;
                        y = to ? py + dy : py;
                        return true;
                    }
                }
            }
            return false;
        }
        return false;
    }
    if (int scene = 0; numberAfter(name, "scene:", scene) || numberAfter(name, "drag:", scene)) {
        const bool drag = name[0] == 'd';
        for (const Zone& z : zones_) {
            if (!z.leaves() || z.scene != scene || !allowed(z)) continue;
            const int32_t cx = (z.area.left + z.area.right) / 2 - view_.left, cy = (z.area.top + z.area.bottom) / 2 - view_.top;
            const bool seen = screen_.contains(cx, cy) && !overExit(cx, cy);
            if (drag == seen) return false;
            x = drag ? std::clamp(cx, screen_.left + 1, screen_.right - 2) : cx;
            y = drag ? std::clamp(cy, screen_.top + 1, screen_.bottom - 2) : cy;
            return true;
        }
        return false;
    }
    const Rect* r = nullptr;
    r = wayOutNamed(name, exits_);
    return middlePoint(r, x, y);
}

std::string DragSurfacePuzzle::testText(const std::string& name) const {
    if (name != "view") return "";
    return std::to_string(view_.left) + "," + std::to_string(view_.top) + "," + std::to_string(view_.right) + "," + std::to_string(view_.bottom);
}

void UTurnPuzzle::places(std::vector<Place>& out) const { out.push_back({-1, area_, shape_}); }

}  // namespace
}  // namespace krol::game
