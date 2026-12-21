// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/board_games.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void PegsPuzzle::facts(std::vector<Fact>& out) const {
    exits_.facts(out);
    outcomeFacts(out, won_);
}

bool PegsPuzzle::testSolve(Engine& e) { return solveWith(e, won_); }

// For tests: "next" is the next click of a way to win, found by search from the board as it stands.
bool PegsPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    Rect r;
    if (name == "exit") {
        if (exits_.empty()) return false;
        r = exits_[0].area;
    } else if (name == "next" && state == State::Run && !ended_) {
        if (plan_.empty() || planFor_ != board_) {
            plan_.clear();
            std::unordered_set<uint64_t> dead;
            uint64_t b = board_;
            std::vector<std::pair<int, int>> moves;
            if (!solve(b, moves, dead)) return false;
            plan_ = moves;
            planFor_ = board_;
        }
        const auto [from, to] = plan_.front();
        r = held_ >= 0 ? hole(to) : hole(from);
    } else {
        return false;
    }
    middlePoint(r, x, y);
    return true;
}

// A way from board `b` to one with no move left and few enough pegs, by depth-first search; boards found to lead
// nowhere are remembered.
bool PegsPuzzle::solve(uint64_t b, std::vector<std::pair<int, int>>& moves, std::unordered_set<uint64_t>& dead) const {
    if (!anyMove(b)) return count(b) <= int(mostLeft_);
    if (dead.count(b) || dead.size() > 2000000) return false;
    static const int ways[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
    for (int i = 0; i < 64; ++i) {
        if (!peg(b, i)) continue;
        for (const auto& w : ways) {
            int mid = 0, end = 0;
            if (!hole(i, w[0], w[1], mid) || !hole(i, 2 * w[0], 2 * w[1], end) || !peg(b, mid) || peg(b, end)) continue;
            moves.push_back({i, end});
            if (solve((b & ~(bit(i) | bit(mid))) | bit(end), moves, dead)) return true;
            moves.pop_back();
        }
    }
    dead.insert(b);
    return false;
}

void BoardGamePuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, won_);
}

bool BoardGamePuzzle::testSolve(Engine& e) { return solveWith(e, won_); }

// For tests: "next" is the card that begins a way of winning from here (the reset button if there is none);
// "card:N" is card N.
bool BoardGamePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    if (state != State::Run || stage_ != Stage::Idle) return false;
    const Rect* r = nullptr;
    if (name == "next") {
        std::array<bool, kMost> used = used_;
        const int card = winningCard(place_, used);
        r = card >= 0 ? &cardPlace_[size_t(card)] : &resetPlace_;
    } else if (int asked = 0; numberAfter(name, "card:", asked)) {
        const size_t n = size_t(asked);
        if (n < cards_) r = &cardPlace_[n];
    }
    if (!r) return false;
    middlePoint(*r, x, y);
    return true;
}

// The first card of an order of play that wins from a place with some cards used, or -1.
int BoardGamePuzzle::winningCard(int32_t place, std::array<bool, kMost>& used) const {
    for (size_t c = 0; c < cards_; ++c) {
        if (used[c]) continue;
        const Card& card = card_[c];
        int32_t to;
        if (place != 0 && place == card.from) to = card.to;
        else if (place != 0 && place + card.amount > target_) continue;
        else to = place + card.amount;
        if (to == target_) return int(c);
        used[c] = true;
        const bool wins = to < target_ && winningCard(to, used) >= 0;
        used[c] = false;
        if (wins) return int(c);
    }
    return -1;
}

void MindPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, won_);
}

bool MindPuzzle::testSolve(Engine& e) { return solveWith(e, won_); }

// For tests: "next" is the click that works toward a row holding the answer; "wrong" the same toward a
// row holding the answer turned round by one place (never right, where no color repeats).
bool MindPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    if ((name != "next" && name != "wrong") || state != State::Run || stage_ != Stage::Playing) return false;
    const size_t shift = name == "wrong" ? 1 : 0;
    const Row& row = rows_[row_];
    const Rect* r = &submitPlace_;
    for (size_t i = 0; i < length_; ++i) {
        const int want = answer_[(i + shift) % length_];
        if (row.ball[i] == want) continue;
        r = held_ == want ? &row.place[i] : &colorPlace_[size_t(want)];
        break;
    }
    middlePoint(*r, x, y);
    return true;
}

std::string MindPuzzle::testText(const std::string& name) const { return name == "left" ? std::to_string(left_) : ""; }

void HighScoreMatchPuzzle::facts(std::vector<Fact>& out) const {
    // (Won only if the score to beat can be reached by play: with no time added for a run, a round has at most
    // one swap that scores for every 800 ms its runs are lit, each taken as a run of five crossing one of three (8
    // tiles) with both bonuses; short of the score wanted, it is a game that is not won, as one meant to be lost
    // is. Only for planning: the game plays as it does.)
    const int32_t goal = best_[0].score > 0 ? best_[0].score : target_;
    const int64_t runs = int64_t(std::max<int16_t>(limitSeconds_, 0)) * 1000 / 800 + 1;
    const int64_t most = runs * (8 * int64_t(std::max<int16_t>(perTile_, 0)) + 2 * (std::max<int16_t>(scoreFor4_, 0) + std::max<int16_t>(scoreFor5_, 0)));
    const bool winnable = timeFor3_ > 0 || timeFor4_ > 0 || timeFor5_ > 0 || most > goal;
    if (winnable && solved_.change.scene != kNoScene) out.push_back({'s', solved_.change.scene, 1, ""});
    if (winnable && solved_.flag.label != kNoFlag) out.push_back({'f', solved_.flag.label, solved_.flag.value, ""});
    sceneFact(out, exit_, "exit");
    sceneFact(out, done_, "exit");
}

bool HighScoreMatchPuzzle::testSolve(Engine& e) { return solveFlagThenScene(e, solved_); }

// For tests: "go", the button by the board; "next", a tile to click toward a run (the first of a swap making
// one, then the second), or the button by the board while the high scores show.
bool HighScoreMatchPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    Rect r;
    if (name == "go" || (name == "next" && stage_ == Stage::Scores)) {
        r = doneAt_;
    } else if (name == "next" && stage_ == Stage::Playing && checkA_ < 0 && checkB_ < 0) {
        const std::pair<int, int> s = swapMaking();
        if (s.first < 0) return false;
        r = place(picked_ ? s.second : s.first);
    } else {
        return false;
    }
    middlePoint(r, x, y);
    return true;
}

std::string HighScoreMatchPuzzle::testText(const std::string& name) const {
    if (name == "score") return std::to_string(score_);
    if (name == "target") return std::to_string(goal_);
    return "";
}

// A swap that makes a run: the two tiles' numbers, or -1s.
std::pair<int, int> HighScoreMatchPuzzle::swapMaking() const {
    const int n = rows_ * cols_;
    for (int a = 0; a < n; ++a) {
        for (int b = a + 1; b < n; ++b) {
            if (grid_[size_t(a)].kind == grid_[size_t(b)].kind) continue;
            std::vector<Cell> trial = grid_;
            std::swap(trial[size_t(a)].kind, trial[size_t(b)].kind);
            for (int t : {a, b}) {
                const int col = t % cols_, row = t / cols_;
                const int16_t kind = trial[size_t(t)].kind;
                int run = 1;
                for (int r = row - 1; r >= 0 && trial[size_t(index(col, r))].kind == kind; --r) ++run;
                for (int r = row + 1; r < rows_ && trial[size_t(index(col, r))].kind == kind; ++r) ++run;
                if (run >= 3) return {a, b};
                run = 1;
                for (int c = col - 1; c >= 0 && trial[size_t(index(c, row))].kind == kind; --c) ++run;
                for (int c = col + 1; c < cols_ && trial[size_t(index(c, row))].kind == kind; ++c) ++run;
                if (run >= 3) return {a, b};
            }
        }
    }
    return {-1, -1};
}

void EscapeGridPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
    sceneFact(out, failed_.change, "failed");
    exitFacts(out, way_);
}

bool EscapeGridPuzzle::testSolve(Engine& e) { return solveFlagThenScene(e, solved_); }

// For tests: "next", a point on the hex the player is best to jump to: the one that, looking several jumps
// ahead with the board sliding as it would, comes nearest a goal soonest (the others' jumps are not foreseen).
bool EscapeGridPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name != "next" || state != State::Run || outcome_ >= 0 || !playerToMove()) return false;
    const Cell target = bestPlayerJump();
    if (!valid(target)) return false;
    const Rect r = cellRect(target);
    for (int32_t py = r.top; py < r.bottom; ++py) {
        for (int32_t px = r.left; px < r.right; ++px) {
            Cell c;
            if (hovered(px, py, c) && c == target) {
                x = px;
                y = py;
                return true;
            }
        }
    }
    return false;
}

// For tests: "racers", where each racer stands and its goals ("P" marks the player).
std::string EscapeGridPuzzle::testText(const std::string& name) const {
    if (name != "racers") return "";
    std::string out;
    for (size_t i = 0; i < racers_.size() && i < cells_.size(); ++i) {
        out += (racers_[i].player ? "P " : "  ") + std::to_string(cells_[i].x) + "," + std::to_string(cells_[i].y) + " goals";
        for (const Cell& g : racers_[i].goals) out += " " + std::to_string(g.x) + "," + std::to_string(g.y);
        out += "; ";
    }
    return out;
}

// For tests: the player's jump that leaves the fewest jumps to a goal once the others have answered it (each as
// the game moves them, by their two-jump look-ahead), never one after which another gets home first.
EscapeGridPuzzle::Cell EscapeGridPuzzle::bestPlayerJump() const {
    if (turn_ >= racers_.size() || !racers_[turn_].player) return {};
    const size_t r = turn_;
    Cell best;
    int32_t bestScore = INT32_MAX;
    for (int dir = 0; dir < directions(); ++dir) {
        const Cell to = step(cells_[r], dir);
        if (!canLand(grid_, cells_, to)) continue;
        if (std::find(racers_[r].goals.begin(), racers_[r].goals.end(), to) != racers_[r].goals.end()) return to;
        Grid grid = grid_;
        std::vector<Cell> cells = cells_;
        cells[r] = to;
        react(grid, cells, cells_[r], to);
        int32_t score = 0;
        for (size_t k = 1; k < racers_.size() && score == 0; ++k) {
            const size_t o = (r + k) % racers_.size();
            if (racers_[o].player) continue;
            Grid g = grid;
            std::vector<Cell> c = cells, path, bestPath;
            int32_t near = INT32_MAX;
            search(o, 0, 2, g, c, path, near, bestPath);
            if (bestPath.empty()) continue;
            const Cell from = cells[o];
            cells[o] = bestPath[0];
            react(grid, cells, from, bestPath[0]);
            if (std::find(racers_[o].goals.begin(), racers_[o].goals.end(), cells[o]) != racers_[o].goals.end()) score = 1000;
        }
        if (score == 0) score = jumpsToGoal(grid, cells, r);
        if (score < bestScore) {
            bestScore = score;
            best = to;
        }
    }
    return best;
}

int32_t EscapeGridPuzzle::jumpsToGoal(const Grid& grid, const std::vector<Cell>& cells, size_t r) const {
    const auto atGoal = [&](const Cell& c) { return std::find(racers_[r].goals.begin(), racers_[r].goals.end(), c) != racers_[r].goals.end(); };
    if (atGoal(cells[r])) return 0;
    struct Node {
        Grid grid;
        std::vector<Cell> cells;
    };
    std::vector<Node> frontier{{grid, cells}};
    std::set<std::string> seen;
    const auto key = [&](const Node& n) {
        std::string k(reinterpret_cast<const char*>(n.grid.data()), n.grid.size() * sizeof(int32_t));
        return k + std::to_string(n.cells[r].x) + "," + std::to_string(n.cells[r].y);
    };
    seen.insert(key(frontier[0]));
    for (int32_t depth = 1; depth <= kDeepest && !frontier.empty() && seen.size() < 400000; ++depth) {
        std::vector<Node> next;
        for (const Node& n : frontier) {
            const Cell here = n.cells[r];
            for (int dir = 0; dir < directions(); ++dir) {
                const Cell to = step(here, dir);
                if (!canLand(n.grid, n.cells, to)) continue;
                if (atGoal(to)) return depth;
                Node m{n.grid, n.cells};
                m.cells[r] = to;
                react(m.grid, m.cells, here, to);
                if (seen.insert(key(m)).second) next.push_back(std::move(m));
            }
        }
        frontier = std::move(next);
    }
    return kFar;
}

void FoxGeesePuzzle::facts(std::vector<Fact>& out) const {
    const auto add = [&](const SoundedEnding& o, const char* why) {
        outcomeFacts(out, o, why);
    };
    for (const Goal& g : goals_) add(g.outcome, "");
    add(trapped_, "");
    add(lost_, "failed");
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

bool FoxGeesePuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    end(e, goals_.empty() ? trapped_ : goals_[0].outcome);
    return true;
}

// For tests: "next" is where to click on the way to trapping the fox: a goose to pick up, or where to put the one
// carried (worked out by looking ahead, the fox answering as well as it could). "next:N" aims to trap it in goal N.
bool FoxGeesePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || foxTurn_ || moving_ || (name.rfind("next", 0) != 0 && name.rfind("forflag:", 0) != 0)) {
        if (name == "exit" && !exits_.empty()) {
            middlePoint(exits_[0].area, x, y);
            return true;
        }
        return false;
    }
    int aim = name.size() > 5 ? std::atoi(name.c_str() + 5) : -1;
    // ("forflag:FLAG": toward the goal whose trapping sets that flag, as the self-play aid asks it.)
    if (name.rfind("forflag:", 0) == 0) {
        aim = -1;
        for (size_t g = 0; g < goals_.size(); ++g) {
            if (goals_[g].outcome.flag.label == std::atoi(name.c_str() + 8)) aim = int(g);
        }
        if (aim < 0) return false;
    }
    // (Plain "next": toward a goal whose flag does not hold yet, where some goal's does; game 16's board is
    // played four times over, for a flag each time.)
    if (aim < 0 && name == "next" && engine_) {
        bool someHeld = false;
        for (const Goal& g : goals_) someHeld = someHeld || (g.outcome.flag.label != kNoFlag && engine_->flag(g.outcome.flag.label, g.outcome.flag.value));
        for (size_t g = 0; someHeld && aim < 0 && g < goals_.size(); ++g) {
            const Flag& f = goals_[g].outcome.flag;
            if (f.label != kNoFlag && !engine_->flag(f.label, f.value)) aim = int(g);
        }
    }
    Board b = board_;
    if (carried_ >= 0) b[size_t(carriedFrom_)] = kGoose;
    int from = -1, to = -1;
    if (!bestGooseMove(b, aim, from, to)) return false;
    const int h = carried_ >= 0 ? (from == carriedFrom_ ? to : carriedFrom_) : from;
    middlePoint(holes_[size_t(h)], x, y);
    return true;
}

std::string FoxGeesePuzzle::testText(const std::string& name) const {
    // (the fox's turn, a goose moving)
    if (name == "busy") return state == State::Run && (foxTurn_ || moving_) ? "1" : "";
    if (name == "goals") {  // (each goal's flag and its holes as the board's letters: * where it wants the fox)
        std::string out;
        for (const Goal& g : goals_) {
            out += (out.empty() ? "" : " ") + std::to_string(g.outcome.flag.label) + ":";
            for (int i = 0; i < kHoles; ++i) out.push_back(g.holds[size_t(i)] ? '*' : '-');
        }
        return out;
    }
    if (name.rfind("prove", 0) == 0) {
        const int aimReq = name.size() > 6 ? std::atoi(name.c_str() + 6) : -1;
        Board start{};
        for (int i = 0; i < kHoles; ++i) {
            const char c = start_[size_t(cell(i))];
            start[size_t(i)] = c == 'F' ? kFox : c == 'G' ? kGoose : kEmpty;
        }
        const int n = int(goals_.size());
        const int first = aimReq >= 0 ? aimReq : 0;
        const int last  = aimReq >= 0 ? aimReq : (n > 0 ? n - 1 : 0);
        for (int g = first; g <= last; ++g) {
            if (!proveConfig(start, g)) return "lose";
        }
        return "win";
    }
    if (name != "board") return "";
    std::string out;
    for (int i = 0; i < kHoles; ++i) out.push_back(board_[size_t(i)] == kFox ? 'F' : board_[size_t(i)] == kGoose ? 'G' : '-');
    return out;
}

// Sanity-check for testText("prove"): verifies the initial board is a valid, playable configuration
// for goal aim. Does NOT prove full solvability (the board is too large for complete minimax);
// it catches configuration errors: missing pieces, empty goals, or a catastrophically lost position.
bool FoxGeesePuzzle::proveConfig(const Board& b, int aim) const {
    if (geese(b) <= 4) return false;
    if (foxAt(b) < 0) return false;
    if (aim >= 0 && size_t(aim) >= goals_.size()) return false;
    int from = -1, to = -1;
    if (!bestGooseMove(b, aim, from, to)) return false;
    // The position must not be immediately lost (score != -100000: geese still have enough pieces).
    return geeseValue(b, kLookAhead, aim, -2000000, 2000000) > -100000;
}

bool FoxGeesePuzzle::bestGooseMove(const Board& b, int aim, int& from, int& to) const {
    // (Kept by board and goal: the self-play aid asks for the same board many times over.)
    const auto key = std::make_pair(b, aim);
    const auto known = bestKnown_.find(key);
    if (known != bestKnown_.end()) {
        from = known->second.first;
        to = known->second.second;
        return from >= 0;
    }
    if (bestKnown_.size() > 20000) bestKnown_.clear();
    int best = -2000000;
    for (int i = 0; i < kHoles; ++i) {
        if (b[size_t(i)] != kGoose) continue;
        for (int s : stepsFrom(b, i)) {
            Board n = b;
            n[size_t(i)] = kEmpty;
            n[size_t(s)] = kGoose;
            const int v = foxValue(n, lookAhead(), aim, -2000000, 2000000);
            if (v > best) best = v, from = i, to = s;
        }
    }
    bestKnown_[key] = {from, to};
    return from >= 0;
}

void MinesweeperPuzzle::facts(std::vector<Fact>& out) const {
    for (const SoundedEnding* o : {&won_, &lost_}) {
        if (o->change.scene != kNoScene) out.push_back({'s', o->change.scene, 1, o == &lost_ ? "failed" : ""});
        if (o->flag.label != kNoFlag) out.push_back({'f', o->flag.label, o->flag.value, o == &lost_ ? "failed" : ""});
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

bool MinesweeperPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    end(e, won_);
    return true;
}

// For tests: "next" cones every thin square (the record's layout is read as the puzzle runs): the cones are taken
// up, then put on the thin squares not coned yet.
bool MinesweeperPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "next") return false;
    Rect r;
    if (holding_ != 1) {
        r = holding_ == 0 ? Rect{-100, -100, -99, -99} : tools_[1].rest;
        if (holding_ == 0) {
            // (Put the shovel down off the rink.)
            x = tools_[0].rest.left + 1;
            y = tools_[0].rest.top + 1;
            return true;
        }
    } else {
        for (size_t i = 0; i < cells_.size(); ++i) {
            if (cells_[i].kind == kThin && !cells_[i].coned) {
                r = cellRect(int32_t(i));
                break;
            }
        }
    }
    if (r.empty()) return false;
    middlePoint(r, x, y);
    return true;
}

void FlashMemoryPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, won_);
}

// For tests: every tile matched, the puzzle ended by its outcome, as the last pair judged would end it.
bool FlashMemoryPuzzle::testSolve(Engine& e) {
    if (state != State::Run || ending_) return false;
    for (Tile& t : tiles_) t.matched = true, t.onBoard = false;
    first_ = second_ = -1;
    judged_ = 0;
    if (won_.flag.label != kNoFlag) e.setFlag(won_.flag);
    won_.sound.play(e);
    ending_ = true;
    handOverEnding(e, won_.change, won_.sound);
    return true;
}

// For tests and the self-play aid: "next" is the tile that matches the one picked, or else a tile still on the
// board. The text "tiles" counts the tiles matched.
bool FlashMemoryPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "next" || second_ >= 0 || ending_) return false;
    const Tile* to = nullptr;
    for (const Tile& t : tiles_) {
        if (t.matched || !t.onBoard) continue;
        if (first_ < 0 || t.key == tiles_[size_t(first_)].key) {
            to = &t;
            break;
        }
    }
    if (!to) return false;
    middlePoint(to->place, x, y);
    return true;
}

std::string FlashMemoryPuzzle::testText(const std::string& name) const {
    if (name != "tiles") return "";
    size_t matched = 0;
    for (const Tile& t : tiles_) matched += t.matched ? 1 : 0;
    return std::to_string(matched) + " of " + std::to_string(tiles_.size());
}

void ScopaPuzzle::facts(std::vector<Fact>& out) const {
    // (A hand ends one way of several: "nobody yet" unlabeled, the hook's way; the others apart, labeled.)
    for (size_t i = 0; i < players_.size(); ++i) {
        const Player& p = players_[i];
        if (p.wonFlag != 0xFFFF) out.push_back({'f', int16_t(p.wonFlag), 1, i == 0 ? "won" : "failed"});
        if (p.dealtFlag != 0xFFFF) out.push_back({'f', int16_t(p.dealtFlag), 1, "dealt" + std::to_string(i)});
    }
    if (noWinnerFlag_ != 0xFFFF) out.push_back({'f', int16_t(noWinnerFlag_), 1, ""});
    if (misdealFlag_ != 0xFFFF) out.push_back({'f', int16_t(misdealFlag_), 1, "misdeal"});
}

// For tests: the hand ended where it stands, its points as they are, as the finish would end it.
bool ScopaPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    moves_.clear();
    waits_.clear();
    endHand(e);
    return true;
}

// For tests and the self-play aid: "next" is the next click of the play the computer's own rule would choose for
// the player (its card, then the table cards, then the button). The text "totals" is the two running totals.
bool ScopaPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "next" || step_ != 2 || current_ != 0 || busy_ || !waits_.empty() || !moves_.empty()) return false;
    const std::vector<Play> plays = legalPlays(0);
    if (plays.empty()) return false;
    const Play best = choose(plays);
    Rect r;
    if (!chosen(0, best.hand)) {
        r = cardPlace(0, best.hand);
    } else {
        for (size_t t : best.taken) {
            if (!chosen(7, t)) {
                r = cardPlace(7, t);
                break;
            }
        }
        if (r.empty()) r = best.taken.empty() ? placeButton_ : captureButton_;
    }
    if (r.empty()) return false;
    middlePoint(r, x, y);
    return true;
}

std::string ScopaPuzzle::testText(const std::string& name) const {
    if (name == "totals") return std::to_string(players_[0].total) + " " + std::to_string(players_[1].total);
    return "";
}

Rect ScopaPuzzle::cardPlace(int pile, size_t i) const {
    const int id = cardIn(pile, i);
    return id >= 0 ? cards_[size_t(id)].look.place : Rect{};
}

void CardGamePuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    if (endScene_ != kNoScene) out.push_back({'s', endScene_, 1, ""});
    if (wonFlag_ != kNoFlag) out.push_back({'f', wonFlag_, 1, ""});
}

bool CardGamePuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    SceneChange to = endChange_;
    to.scene = endScene_;
    e.changeScene(to);
    e.setFlag(wonFlag_, 1);
    finish();
    return true;
}

// "ask": where to click to ask for a column the player can ask for; one the opponent holds, if there is one.
// "exit": the exit area.
bool CardGamePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const Rect* r = nullptr;
    if (name == "exit") {
        r = &exitSpot_;
    } else if (name == "ask") {
        int32_t pick = -1;
        for (int32_t col = 0; col < cols_; ++col) {
            const int32_t held = boards_[1].count[size_t(col)];
            if (held < 1 || held > 2) continue;
            if (pick < 0 || (boards_[0].count[size_t(col)] > 0 && boards_[0].count[size_t(pick)] == 0)) pick = col;
        }
        if (pick < 0) {
            // Nothing to ask for just now: a place where a click does nothing.
            r = usesButtons_ ? &buttons_[0] : &places_[0][0];
        } else if (usesButtons_) {
            r = &buttons_[size_t(pick)];
        } else {
            for (int32_t row = 0; row < std::min<int32_t>(rows_, 3) && !r; ++row) {
                if (boards_[1].has[size_t(row)][size_t(pick)]) r = &places_[size_t(row)][size_t(pick)];
            }
        }
    }
    if (!r) return false;
    middlePoint(*r, x, y);
    return true;
}

// "score": the two scores, the opponent's first. "turn": whose turn it is.
std::string CardGamePuzzle::testText(const std::string& name) const {
    if (name == "score") return std::to_string(boards_[0].score) + " " + std::to_string(boards_[1].score);
    if (name == "turn") return turn_ == 1 ? "player" : "opponent";
    return "";
}

void MatchPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, won_);
}

bool MatchPuzzle::testSolve(Engine& e) { return solveWith(e, won_); }

// "swapA" and "swapB": two tiles whose swap makes a run, or failing that brings one nearer, or failing
// that the shuffle button. "shuffle" and "exit": those areas.
bool MatchPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const Rect* area = name == "shuffle" ? &shuffleSpot_ : name == "exit" ? &exitSpot_ : nullptr;
    if (area) {
        middlePoint(*area, x, y);
        return true;
    }
    if (name != "swapA" && name != "swapB") return false;
    std::vector<int16_t> kinds;
    for (const Cell& c : cells_) kinds.push_back(c.kind);
    const int32_t count = rows_ * cols_;
    for (int32_t a = 0; a < count; ++a) {
        for (int32_t b = a + 1; b < count; ++b) {
            if (kinds[size_t(a)] == kinds[size_t(b)]) continue;
            std::swap(kinds[size_t(a)], kinds[size_t(b)]);
            const bool runs = longestRun(kinds, a / cols_, a % cols_) >= 3 || longestRun(kinds, b / cols_, b % cols_) >= 3;
            std::swap(kinds[size_t(a)], kinds[size_t(b)]);
            if (!runs) continue;
            const int32_t at = name == "swapA" ? a : b;
            x = cellLeft(at % cols_) + cellW_ / 2;
            y = cellTop(at / cols_) + cellH_ / 2;
            return true;
        }
    }
    // No single swap makes a run. Bring two tiles of a kind that has three side by side, so the next one can.
    for (int32_t a = 0; a < count; ++a) {
        std::vector<int32_t> same;
        for (int32_t b = 0; b < count; ++b) {
            if (kinds[size_t(b)] == kinds[size_t(a)]) same.push_back(b);
        }
        if (same.size() < 3 || same[0] != a) continue;
        const int32_t beside = a % cols_ + 1 < cols_ ? a + 1 : a - 1;
        if (kinds[size_t(beside)] == kinds[size_t(a)]) continue;
        const int32_t at = name == "swapA" ? same[1] : beside;
        x = cellLeft(at % cols_) + cellW_ / 2;
        y = cellTop(at / cols_) + cellH_ / 2;
        return true;
    }
    // No kind has three tiles: only a new deal helps.
    middlePoint(shuffleSpot_, x, y);
    return true;
}

// "rounds": how many rounds have started. "score": the score.
std::string MatchPuzzle::testText(const std::string& name) const {
    if (name == "rounds") return std::to_string(rounds_);
    if (name == "score") return std::to_string(score_);
    return "";
}

int32_t MatchPuzzle::longestRun(const std::vector<int16_t>& kinds, int32_t row, int32_t col) const {
    const int16_t kind = kinds[size_t(row * cols_ + col)];
    const RunSpan run = runSpan(row, col, rows_, cols_, [&](int32_t r, int32_t c) { return kinds[size_t(r * cols_ + c)] == kind; });
    return std::max(run.down - run.up, run.right - run.left) + 1;
}

void MemoryPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, won_);
}

bool MemoryPuzzle::testSolve(Engine& e) { return solveWith(e, won_); }

// "pairNa" and "pairNb": the cards of the Nth pair not yet found, counting from 0.
// "oddA" and "oddB": two cards not yet found that do not match.
bool MemoryPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    std::vector<std::pair<size_t, size_t>> pairs;
    std::vector<size_t> down;
    for (size_t i = 0; i < cards_.size(); ++i) {
        if (cards_[i].matched || int32_t(i) / perPage_ != page_) continue;
        down.push_back(i);
    }
    std::vector<bool> taken(cards_.size(), false);
    for (size_t a : down) {
        if (taken[a]) continue;
        for (size_t b : down) {
            if (b <= a || taken[b] || cards_[a].face != cards_[b].face) continue;
            taken[a] = taken[b] = true;
            pairs.emplace_back(a, b);
            break;
        }
    }
    size_t card = cards_.size();
    // ("next": the card to turn now on a plain way through: the twin of a card that lies face up alone, or
    // else the first card of the first pair still down on this page; with no pair left on the page, the
    // place that turns to the next page. Nothing while two cards are up.)
    if (name == "next") {
        if (state != State::Run || stage_ != Stage::Playing || isWon_ || isLost_ || turningBack_ || (first_ && second_)) return false;
        if (first_) {
            for (size_t i : down) {
                if (&cards_[i] != first_ && !cards_[i].showing && cards_[i].face == first_->face) card = i;
            }
            // (Its twin on another page: that page is turned to first, the card left up.)
            if (card >= cards_.size() && hasPageMarks_ && pages_ > 1) {
                for (size_t i = 0; i < cards_.size(); ++i) {
                    if (&cards_[i] == first_ || cards_[i].matched || cards_[i].face != first_->face) continue;
                    const Rect& to = pageSpots_[size_t(page_)][size_t(int32_t(i) / perPage_)];
                    middlePoint(to, x, y);
                    return !to.empty();
                }
            }
        } else if (!pairs.empty()) {
            card = pairs.front().first;
        } else if (!down.empty() && hasPageMarks_ && pages_ > 1) {
            // (No pair left on this page: a card of a pair split between pages is turned up.)
            card = down.front();
        } else if (hasPageMarks_ && pages_ > 1) {
            const Rect& to = pageSpots_[size_t(page_)][size_t((page_ + 1) % pages_)];
            middlePoint(to, x, y);
            return !to.empty();
        }
    } else
    if (name.rfind("pair", 0) == 0 && name.size() > 5) {
        const size_t n = size_t(std::atoi(name.substr(4, name.size() - 5).c_str()));
        if (n < pairs.size()) card = name.back() == 'a' ? pairs[n].first : pairs[n].second;
    } else if ((name == "oddA" || name == "oddB") && pairs.size() >= 2) {
        card = name == "oddA" ? pairs[0].first : pairs[1].first;
    }
    if (card >= cards_.size()) return false;
    const Rect& r = places_[card % size_t(perPage_)];
    middlePoint(r, x, y);
    return true;
}

void BulPuzzle::facts(std::vector<Fact>& out) const {
    if (noComputerPlayer_) {
        exitFacts(out, lostEnd_);
        outcomeFacts(out, solvedEnd_);
        return;
    }
    sceneFact(out, finished_);
    flagFact(out, wonFlag_);
}

bool BulPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    if (noComputerPlayer_) {
        solvedEnd_.apply(e);
        finish();
        return true;
    }
    e.changeScene(finished_);
    e.setFlag(wonFlag_);
    finish();
    return true;
}

// "roll", "pass", "reset", "exit": the middle of that button. "next" (while a button may be pressed): first throws
// are thrown; for a second throw, the choice whose next throw gives the player's side the better chance, one throw
// ahead: the player's capture counted for, the other side's against (a side played for the opponent with no computer
// player is played to lose).
bool BulPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name == "next") {
        if (state != State::Run || pressed_ || over_ || stage_ != Stage::Idle) return false;
        if (!twoPlayers_ && !noComputerPlayer_ && phase_ >= 2) return false;
        bool pass = false;
        if (phase_ == 1 || phase_ == 3) {
            // (A throw: four dice, the number marked, none counting five: 1 4/16, 2 6/16, 3 4/16, 4 1/16, 5 1/16.)
            static const double kChance[6] = {0, 4 / 16.0, 6 / 16.0, 4 / 16.0, 1 / 16.0, 1 / 16.0};
            const int32_t n = int32_t(cells_);
            const int32_t gap = (int32_t(position_[1]) - int32_t(position_[0]) + n) % n;
            const auto hit = [&](int32_t g) { return g >= 1 && g <= 5 ? kChance[g] : 0.0; };
            const double sign = phase_ == 1 ? 1.0 : -1.0;  // the mover's capture: good for the player when it is the player
            const double passValue = -sign * hit(gap);
            double rollValue = sign * hit(gap);
            for (int32_t t = 1; t <= 5; ++t) {
                if (t == gap) continue;
                const int32_t after = t < gap ? gap - t : n - (t - gap);
                rollValue += kChance[t] * (-sign * hit(after));
            }
            pass = passValue >= rollValue;
        }
        const Rect& b = buttonDest_[pass ? kPass : kRoll];
        // (The pass button takes clicks a little inside its picture: see tap.)
        x = (b.left + b.right) / 2;
        y = pass ? (b.top + b.bottom) / 2 + 3 : (b.top + b.bottom) / 2;
        return true;
    }
    const Rect* r = name == "roll" ? &buttonDest_[kRoll] : name == "pass" ? &buttonDest_[kPass] :
                    name == "reset" ? &buttonDest_[kReset] : name == "exit" ? &exitSpot_ : nullptr;
    if (!r) return false;
    middlePoint(*r, x, y);
    return true;
}

}  // namespace
}  // namespace krol::game
