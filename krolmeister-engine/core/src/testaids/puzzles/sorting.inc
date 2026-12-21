// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/sorting.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void DropSortPuzzle::facts(std::vector<Fact>& out) const {
    exits_.facts(out);
    outcomeFacts(out, won_);
}

bool DropSortPuzzle::testSolve(Engine& e) { return solveWith(e, won_); }

// For tests: "next" is the piece nearest the belt's end, or, with one in hand, the middle of a bin that takes it.
bool DropSortPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name == "exit") {
        if (exits_.empty()) return false;
        middlePoint(exits_[0].area, x, y);
        return true;
    }
    if (name != "next" || state != State::Run || ended_) return false;
    if (held_ >= 0) {
        for (const Bin& b : bins_) {
            if (std::find(b.takes.begin(), b.takes.end(), held_) != b.takes.end()) {
                middlePoint(b.area, x, y);
                return true;
            }
        }
        return false;
    }
    if (onBelt_.empty()) return false;
    // (Aimed where the piece will be as the click lands: the button comes up a tenth of a second on, and is heard
    // the frame after; the narrowest piece is 13 wide.)
    const Rect r = placeOf(onBelt_.front(), lastNow_ + 132);
    if (r.left < beltLeft_.left + (hosePlace_.right - hosePlace_.left) / 2) return false;  // (still under the hose)
    middlePoint(r, x, y);
    return true;
}

// For tests: "state" is the pieces given so far, the mistakes, the pieces on the belt and the kind in hand.
std::string DropSortPuzzle::testText(const std::string& name) const {
    if (name != "state") return "";
    return std::to_string(given_) + " given, " + std::to_string(mistakes_) + " mistakes, " + std::to_string(onBelt_.size()) +
           " on the belt, holding " + std::to_string(held_) +
           (onBelt_.empty() ? "" : ", first at " + std::to_string(placeOf(onBelt_.front(), lastNow_).left) + " kind " +
                                   std::to_string(onBelt_.front().kind));
}

void ScalePuzzle::facts(std::vector<Fact>& out) const {
    exits_.facts(out);
    // (For planning: the solve needs the slugs that a way of lighting every figure uses, worked out as if every
    // slug were had. Without them the puzzle cannot be played through.)
    std::string needs;
    available_.assign(coins_.size(), true);
    std::vector<int> side(coins_.size(), 0);
    std::vector<size_t> order;
    if (plan(0, side, order)) {
        for (size_t c : order) needs += (needs.empty() ? "" : "&") + std::string("i") + std::to_string(coins_[c].item) + "=1";
    }
    outcomeFacts(out, solved_, needs);
}

bool ScalePuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is the next click of a plan that lights the figures in turn (worked out afresh each time
// from where the coins are); "exit" the way out.
bool ScalePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    Rect r;
    if (name == "exit") {
        if (exits_.empty()) return false;
        r = exits_[0].area;
    } else if (name == "next" && state == State::Run && !solvedSeen_) {
        if (!nextClick(r)) return false;
    } else {
        return false;
    }
    middlePoint(r, x, y);
    return true;
}

// For tests: "state" is each coin's place (L, R, T, H for the hand, - if not there) by its value, and the tilt.
std::string ScalePuzzle::testText(const std::string& name) const {
    if (name != "state") return "";
    std::string out;
    for (size_t c = 0; c < coins_.size(); ++c) {
        char where = '-';
        if (held_ == int(c)) where = 'H';
        for (int k : left_.coins) where = k == int(c) ? 'L' : where;
        for (int k : right_.coins) where = k == int(c) ? 'R' : where;
        for (int k : tray_.coins) where = k == int(c) ? 'T' : where;
        out += std::to_string(coins_[c].value) + where + " ";
    }
    return out + "tilt " + std::to_string(tilt_);
}

bool ScalePuzzle::nextClick(Rect& r) const {
    available_.assign(coins_.size(), false);
    std::vector<int> now(coins_.size(), 0);
    for (Group g : {Group::Left, Group::Right, Group::Tray}) {
        const Slots& s = group(g);
        for (int c : s.coins) {
            if (c < 0) continue;
            available_[size_t(c)] = true;
            if (g != Group::Tray) now[size_t(c)] = g == Group::Left ? -1 : 1;
        }
    }
    if (held_ >= 0) available_[size_t(held_)] = true;
    std::vector<int> wanted = now;
    std::vector<size_t> order;
    const bool fits = plan(0, wanted, order);
    // Where each coin should be: a coin on the wrong pan, or on a pan when no plan keeps it there, goes back.
    const auto emptyIn = [&](Group g) -> const Rect* {
        const Slots& s = group(g);
        for (size_t k = 0; k < s.places.size(); ++k) {
            if (s.coins[k] < 0) return &s.places[k];
        }
        return nullptr;
    };
    if (held_ >= 0) {
        // (The coin in hand goes to its pan only if it is the next to go on; else back to the tray.)
        const int to = fits && !order.empty() && order.front() == size_t(held_) ? wanted[size_t(held_)] : 0;
        const Rect* place = emptyIn(to < 0 ? Group::Left : to > 0 ? Group::Right : Group::Tray);
        if (!place) return false;
        r = *place;
        return true;
    }
    if (!fits) {
        for (Group g : {Group::Left, Group::Right}) {
            const Slots& s = group(g);
            for (size_t k = 0; k < s.coins.size(); ++k) {
                if (s.coins[k] >= 0) {
                    r = s.places[k];
                    return true;
                }
            }
        }
        return false;
    }
    if (order.empty()) return false;
    for (size_t k = 0; k < tray_.coins.size(); ++k) {
        if (tray_.coins[k] == int(order.front())) {
            r = tray_.places[k];
            return true;
        }
    }
    return false;
}

// A plan for the coins: for each figure in turn, coins added (to whichever pan) so that its count of coins makes
// its number. `side` gives each coin -1 (left), +1 (right) or 0 (off the pans).
// `order` gets the coins added, in the order they must go on: a figure is weighed the moment its count is on.
bool ScalePuzzle::plan(size_t target, std::vector<int>& side, std::vector<size_t>& order) const {
    if (target >= targets_.size()) return true;
    const Target& t = targets_[target];
    int count = 0, diff = 0;
    for (size_t c = 0; c < side.size(); ++c) count += side[c] != 0, diff += side[c] * coins_[c].value;
    if (count > int(t.count)) return false;
    if (count == int(t.count)) return std::abs(diff) == t.number && plan(target + 1, side, order);
    for (size_t c = 0; c < side.size(); ++c) {
        if (side[c] != 0 || !available_[c]) continue;
        for (int s : {1, -1}) {
            side[c] = s;
            order.push_back(c);
            if (plan(target, side, order)) return true;
            order.pop_back();
            side[c] = 0;
        }
    }
    return false;
}

void SortPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool SortPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is where a plain way of sorting would click now.
bool SortPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    if (name != "next" || state != State::Run || isSolved_) return false;
    for (int32_t i = 0; i < rows_ * columns_; ++i) {
        const int32_t r = i / columns_, c = i % columns_;
        const bool right = same(now_[r][c], want_[r][c]);
        if (right || (hasHeld_ ? !same(held_, want_[r][c]) : now_[r][c].empty)) continue;
        const Rect cell = cellAt(r, c);
        middlePoint(cell, x, y);
        return true;
    }
    return false;
}

void WeightSortPuzzle::facts(std::vector<Fact>& out) const {
    bool anyCounts = false;
    for (const Container& c : containers_) anyCounts = anyCounts || c.counts;
    if (anyCounts) {
        outcomeFacts(out, outcomes_[0]);
    }
    exitFacts(out, way_);
}

bool WeightSortPuzzle::testSolve(Engine& e) { return solveFlagThenScene(e, outcomes_[0]); }

// For tests: "next", a click toward the first outcome: what a counting container lacks brought to it, then its
// number brought within bounds, things put where nothing counts them.
bool WeightSortPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name != "next" || state != State::Run || outcome_ >= 0) return false;
    if (carried_ >= 0) {
        const int32_t to = whereTo(things_[size_t(carried_)]);
        if (to < 0) return false;
        const Rect& a = containers_[size_t(to)].area;
        middlePoint(a, x, y);
        return true;
    }
    for (size_t i = 0; i < things_.size(); ++i) {
        const Thing& t = things_[i];
        if (t.in < 0 || !canTake(t) || !worthMoving(t)) continue;
        if (pointOn(int32_t(i), x, y)) return true;
    }
    return false;
}

// For tests: a point on a thing that no thing drawn later covers.
bool WeightSortPuzzle::pointOn(int32_t index, int32_t& x, int32_t& y) const {
    const Rect& r = things_[size_t(index)].at;
    for (int32_t py = r.top + 1; py < r.bottom - 1; py += 2) {
        for (int32_t px = r.left + 1; px < r.right - 1; px += 2) {
            if (thingAt(px, py) == index) {
                x = px;
                y = py;
                return true;
            }
        }
    }
    return false;
}

// For tests: whether moving a thing brings the first outcome nearer: a counting container lacking its kind
// elsewhere, or its own container counting and over its bounds, or holding it beyond what it keeps while short
// elsewhere.
bool WeightSortPuzzle::worthMoving(const Thing& t) const {
    const Container& here = containers_[size_t(t.in)];
    const bool spare = countIn(t.in, t.kind) > listed(here.keep, t.kind);
    if (!spare && here.counts) return false;
    if (here.counts && number(size_t(t.in)) >= here.bounds[0].below) return true;
    for (size_t c = 0; c < containers_.size(); ++c) {
        if (int32_t(c) == t.in || !containers_[c].counts || !takes(c, t)) continue;
        if (countIn(int32_t(c), t.kind) < listed(containers_[c].keep, t.kind)) return true;
        const int32_t n = number(c), add = containers_[c].weighs ? kinds_[size_t(t.kind)].weight : 1;
        if (n <= containers_[c].bounds[0].above && n + add < containers_[c].bounds[0].below && !here.counts) return true;
    }
    return false;
}

// For tests: where a carried thing goes: a counting container lacking its kind, then one under its bounds that it
// keeps within them, then one that does not count, then back.
int32_t WeightSortPuzzle::whereTo(const Thing& t) const {
    for (size_t c = 0; c < containers_.size(); ++c) {
        if (int32_t(c) != from_ && containers_[c].counts && takes(c, t) && countIn(int32_t(c), t.kind) < listed(containers_[c].keep, t.kind)) {
            return int32_t(c);
        }
    }
    for (size_t c = 0; c < containers_.size(); ++c) {
        if (int32_t(c) == from_ || !containers_[c].counts || !takes(c, t)) continue;
        const int32_t n = number(c), add = containers_[c].weighs ? kinds_[size_t(t.kind)].weight : 1;
        if (n <= containers_[c].bounds[0].above && n + add < containers_[c].bounds[0].below) return int32_t(c);
    }
    for (size_t c = 0; c < containers_.size(); ++c) {
        if (int32_t(c) != from_ && !containers_[c].counts && takes(c, t)) return int32_t(c);
    }
    return from_;
}

void BookSortPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, won_);
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: no loose book left and none carried, the puzzle ended by its outcome, as the last book shelved
// would end it.
bool BookSortPuzzle::testSolve(Engine& e) {
    if (state != State::Run || ending_) return false;
    loose_.clear();
    carried_ = -1;
    if (won_.flag.label != kNoFlag) e.setFlag(won_.flag);
    won_.sound.play(e);
    ending_ = true;
    handOverEnding(e, won_.change, won_.sound);
    return true;
}

// For tests and the self-play aid: "next" is the next click of a packing found by trying the books in turn
// into the first free cell (a loose book to take up, or the cell to put the one carried down at). The text
// "books" counts the books shelved.
bool BookSortPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "next" || ending_) return false;
    if (packing_.empty() && !pack()) return false;
    if (carried_ >= 0) {
        const auto& [tx, ty] = packing_[size_t(carried_)];
        const Book& b = books_[size_t(carried_)];
        x = cell0_.left + (tx + b.holdX / cellW()) * cellW() + cellW() / 2;
        y = cell0_.top + (ty + b.holdY / cellH()) * cellH() + cellH() / 2;
        return true;
    }
    for (int i : loose_) {
        const Book& b = books_[size_t(i)];
        if (b.cells.empty()) continue;
        x = b.start.left + b.cells[0].first * cellW() + cellW() / 2;
        y = b.start.top + b.cells[0].second * cellH() + cellH() / 2;
        if (looseAt(x, y) == i) return true;
    }
    return false;
}

std::string BookSortPuzzle::testText(const std::string& name) const {
    if (name != "books") return "";
    return std::to_string(placed_.size()) + " of " + std::to_string(books_.size());
}

// A packing of every book onto the shelf: the first free cell (row by row) is filled by the first book left
// that fits with its first cell there.
bool BookSortPuzzle::pack() const {
    std::vector<int> grid(size_t(std::max(cols_ * rows_, 0)), -1);
    std::vector<std::pair<int32_t, int32_t>> at(books_.size(), {0, 0});
    std::vector<bool> used(books_.size(), false);
    size_t tries = 0;
    std::function<bool()> go = [&]() -> bool {
        if (++tries > 2000000) return false;
        const auto free = std::find(grid.begin(), grid.end(), -1);
        if (free == grid.end()) return std::all_of(used.begin(), used.end(), [](bool u) { return u; });
        const int32_t fx = int32_t(free - grid.begin()) % cols_, fy = int32_t(free - grid.begin()) / cols_;
        for (size_t i = 0; i < books_.size(); ++i) {
            if (used[i] || books_[i].cells.empty()) continue;
            const Book& b = books_[i];
            // (Its first cell, row by row, is the one that goes in the free cell.)
            auto first = *std::min_element(b.cells.begin(), b.cells.end(), [](const auto& a, const auto& c) {
                return a.second != c.second ? a.second < c.second : a.first < c.first;
            });
            const int32_t left = fx - first.first, top = fy - first.second;
            bool fits = true;
            for (const auto& [cx, cy] : b.cells) {
                const int32_t gx = left + cx, gy = top + cy;
                fits = fits && gx >= 0 && gy >= 0 && gx < cols_ && gy < rows_ && grid[size_t(gy * cols_ + gx)] < 0;
            }
            if (!fits) continue;
            for (const auto& [cx, cy] : b.cells) grid[size_t((top + cy) * cols_ + left + cx)] = int(i);
            used[i] = true;
            at[i] = {left, top};
            if (go()) return true;
            used[i] = false;
            for (const auto& [cx, cy] : b.cells) grid[size_t((top + cy) * cols_ + left + cx)] = -1;
        }
        return false;
    };
    if (!go()) return false;
    packing_ = at;
    return true;
}

}  // namespace
}  // namespace krol::game
