// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/raycast_maze.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void RaycastPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
}

bool RaycastPuzzle::testSolve(Engine& e) {
    if (state != State::Run || !running_) return false;
    end(e);
    return true;
}

// For tests: "steer", where to hold the pointer down (as "follow" does) to walk toward the nearest exit: the button
// held walks forward, and the pointer's move from its last place turns the view (5 a pixel). The way is the shortest
// over the map's cells (open ones and doors, as the walk's own bumping takes them), aimed at the middle of the next cell of it.
// "center", the middle of the view, for the pointer to be moved to (no button down) when a turn would take it out.
bool RaycastPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || !running_ || exitStage_ != 0) return false;
    if (name == "center") {
        x = cx_;
        y = cy_;
        return true;
    }
    if (name != "steer" || exits_.empty()) return false;
    constexpr int kSide = RaycastMaps::kSide;
    const auto open = [&](int r, int c) {
        const uint32_t w = wallAt(r, c);
        return w == 0 || (w & kDoor) != 0;
    };
    const int sr = row_ >> 7, sc = col_ >> 7;
    std::vector<int> from(size_t(kSide) * kSide, -1);
    std::vector<int> queue{sr * kSide + sc};
    from[size_t(sr * kSide + sc)] = sr * kSide + sc;
    int found = -1;
    for (size_t head = 0; head < queue.size() && found < 0; ++head) {
        const int cell = queue[head], r = cell / kSide, c = cell % kSide;
        for (const auto& [er, ec] : exits_) {
            if (er == r && ec == c) found = cell;
        }
        static const int kStep[4][2] = {{0, 1}, {-1, 0}, {0, -1}, {1, 0}};
        for (const auto& d : kStep) {
            const int nr = r + d[0], nc = c + d[1];
            if (nr < 0 || nc < 0 || nr >= kSide || nc >= kSide || !open(nr, nc)) continue;
            const int next = nr * kSide + nc;
            if (from[size_t(next)] >= 0) continue;
            from[size_t(next)] = cell;
            queue.push_back(next);
        }
    }
    if (found < 0) return false;
    // (The first cell of the way after the one stood in; the exit itself when it is the one stood in.)
    int step = found;
    while (from[size_t(step)] != sr * kSide + sc && step != sr * kSide + sc) step = from[size_t(step)];
    // (Aimed at the next cell's middle; but first at the middle of the cell stood in while the walker is off its line
    // across the way, as a corner's bump stops a walk that cuts it.)
    double tr = (step / kSide) * 128 + 64, tc = (step % kSide) * 128 + 64;
    const bool across = (step / kSide) == sr;  // (the way goes east or west)
    const int32_t off = across ? (row_ & 127) - 64 : (col_ & 127) - 64;
    if (std::abs(off) > 24 && step != sr * kSide + sc) {
        tr = sr * 128 + 64;
        tc = sc * 128 + 64;
    }
    const double want = std::atan2(double(row_) - tr, tc - double(col_)) * 4096.0 / (2.0 * 3.14159265358979);
    int32_t turn = int32_t(std::lround(want)) - angle_;
    while (turn > 2048) turn -= 4096;
    while (turn <= -2048) turn += 4096;
    // (A turn goes as far as the pointer may go before the view's edge; once there, the point is not named, so that the
    // pointer is first brought back to the middle with the button up.)
    const int32_t margin = 40, to = std::clamp(prevX_ + turn / 5, l_ + margin, r_ - margin);
    if (turn / 5 != 0 && std::abs(to - prevX_) < 2) return false;
    x = to;
    y = cy_;
    return true;
}

// For tests: "place", where the walker stands (row and column in 128ths of a cell, the cell, the angle), whether the
// pointer counts as in the view, and the exits' cells.
std::string RaycastPuzzle::testText(const std::string& name) const {
    if (name == "around") {
        // (The map words of the cells about the walker's, row by row, in hex.)
        std::string out;
        const int r0 = row_ >> 7, c0 = col_ >> 7;
        for (int r = r0 - 2; r <= r0 + 2; ++r) {
            for (int c = c0 - 2; c <= c0 + 2; ++c) {
                char buf[16];
                std::snprintf(buf, sizeof buf, "%x ", unsigned(wallAt(r, c)));
                out += buf;
            }
            out += "| ";
        }
        return out;
    }
    if (name != "place") return "";
    std::string out = std::to_string(row_) + " " + std::to_string(col_) + " cell " + std::to_string(row_ >> 7) + "," +
                      std::to_string(col_ >> 7) + " angle " + std::to_string(angle_) + (inView_ ? " in-view" : " out") +
                      " prev " + std::to_string(prevX_) + " exits";
    for (const auto& [r, c] : exits_) out += " " + std::to_string(r) + "," + std::to_string(c);
    return out;
}

}  // namespace
}  // namespace krol::game
