// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/pieces.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void RippedLetterPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool RippedLetterPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is where a plain way of solving would click now (the piece in hand to its place; else
// the first misplaced piece taken up; else the first piece turned wrongly, on its top strip).
bool RippedLetterPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    if (name != "next" || isSolved_ || state != State::Run) return false;
    const Answer& a = wanted_[0];
    size_t n = count_;
    const Rect* part = &takePart_;
    if (held_ >= 0) {
        for (size_t i = 0; i < count_; ++i) {
            if (a.piece[i] == held_) n = i;
        }
    } else {
        for (size_t i = 0; i < count_ && n == count_; ++i) {
            if (piece_[i] != a.piece[i]) n = i;
        }
        for (size_t i = 0; i < count_ && n == count_; ++i) {
            if (turn_[i] != (a.turn[i] & 3)) {
                n = i;
                part = &turnPart_;
            }
        }
    }
    if (n == count_) return false;
    x = place_[n].left + (part->left + part->right) / 2;
    y = place_[n].top + (part->top + part->bottom) / 2;
    return true;
}

void StepObjectsPuzzle::facts(std::vector<Fact>& out) const {
    exits_.facts(out);
    outcomeFacts(out, won_);
}

bool StepObjectsPuzzle::testSolve(Engine& e) { return solveWith(e, won_); }

// For tests: "next" follows the routine: the thing of the next step, then its cell; if the steps taken have
// left the routine, the start cell of a thing that has moved, which starts it afresh.
bool StepObjectsPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    Rect r;
    if (name == "exit") {
        if (exits_.empty()) return false;
        r = exits_[0].area;
    } else if (name == "next" && state == State::Run && !solved_ && stage_ == Stage::Idle) {
        const bool onTrack = std::equal(taken_.begin(), taken_.end(), routine_.begin(),
                                        [](const Step& a, const Step& b) { return a.thing == b.thing && a.row == b.row && a.column == b.column; }) &&
                             taken_.size() <= routine_.size();
        if (!onTrack) {
            if (held_ >= 0) {
                const Thing& t = things_[size_t(held_)];
                r = cell(t, t.startRow, t.startColumn);
            } else {
                for (const Thing& t : things_) {
                    if (t.row != t.startRow || t.column != t.startColumn) {
                        r = cell(t, t.startRow, t.startColumn);
                        break;
                    }
                }
            }
        } else if (taken_.size() < routine_.size()) {
            const Step& s = routine_[taken_.size()];
            if (held_ >= 0 && held_ != s.thing) {
                const Thing& t = things_[size_t(held_)];
                r = cell(t, t.row, t.column);  // (put back where it was)
            } else if (held_ >= 0) {
                r = cell(things_[s.thing], s.row, s.column);
            } else if (s.thing < things_.size()) {
                const Thing& t = things_[s.thing];
                r = cell(t, t.row, t.column);
            }
        }
        if (r.empty()) return false;
    } else {
        return false;
    }
    middlePoint(r, x, y);
    return true;
}

void BlocksPuzzle::facts(std::vector<Fact>& out) const {
    exits_.facts(out);
    outcomeFacts(out, solved_);
}

bool BlocksPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is the next click toward every shape in place: a shape in the wrong cell (or turned wrong)
// taken up, or the one in hand put in a cell that wants it once it is turned right; "turn" and "unturned" are where
// a click of the right button turns the shape in hand, while it is not turned as a cell wanting it needs.
bool BlocksPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    Rect r;
    if (name == "exit") {
        if (exits_.empty()) return false;
        r = exits_[0].area;
    } else if (state != State::Run || isSolved_ || turning_) {
        return false;
    } else if (name == "turn" || name == "unturned") {
        if (held_ < 0 || hasTurntable() || heldTurn_ == wantedTurnFor(held_)) return false;
        r = cells_.empty() ? Rect{} : cells_[0].spot;
    } else if (name == "next") {
        if (held_ >= 0) {
            if (!hasTurntable() && heldTurn_ != wantedTurnFor(held_)) return false;  // (turned first)
            const int c = cellWanting(held_);
            if (c < 0) return false;
            r = cells_[size_t(c)].spot;
        } else {
            for (const Cell& c : cells_) {
                if (c.shape >= 0 && (c.shape != c.wantShape || c.turn != c.wantTurn)) {
                    r = c.spot;
                    break;
                }
            }
            if (r.empty()) return false;
        }
    } else {
        return false;
    }
    middlePoint(r, x, y);
    return !r.empty();
}

uint16_t BlocksPuzzle::wantedTurnFor(int16_t shape) const {
    const int c = cellWanting(shape);
    return c >= 0 ? cells_[size_t(c)].wantTurn : 0;
}

int BlocksPuzzle::cellWanting(int16_t shape) const {
    for (size_t i = 0; i < cells_.size(); ++i) {
        if (cells_[i].wantShape == shape && (cells_[i].shape != shape || cells_[i].turn != cells_[i].wantTurn)) return int(i);
    }
    return -1;
}

void TileMovePuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool TileMovePuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is the click that begins a shortest way of getting the block out from here.
bool TileMovePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    if (name != "next" || state != State::Run || stage_ != Stage::Idle) return false;
    int block = -1, way = 0;
    bool across = true;
    if (!firstMove(block, way, across)) return false;
    const Rect spot = clickArea(blocks_[size_t(block)], way, across);
    middlePoint(spot, x, y);
    return true;
}

// A search over the boards that clicks can reach, nearest first, for the first click of a shortest way out.
bool TileMovePuzzle::firstMove(int& block, int& way, bool& across) const {
    const auto key = [](const std::vector<Block>& all) {
        std::string k;
        for (const Block& b : all) {
            k.push_back(char(b.col));
            k.push_back(char(b.row));
        }
        return k;
    };
    struct Node {
        std::vector<Block> all;
        int block, way;
        bool across;
    };
    std::map<std::string, bool> seen;
    std::vector<Node> now{{blocks_, -1, 0, true}}, next;
    seen[key(blocks_)] = true;
    while (!now.empty() && seen.size() < 400000) {
        next.clear();
        for (const Node& n : now) {
            for (size_t i = 0; i < n.all.size(); ++i) {
                for (int d = 0; d < 4; ++d) {
                    const bool a = d < 2;
                    const int w = d % 2 ? 1 : -1;
                    if (!moves(n.all[i], a) || !canStep(n.all, i, w, a)) continue;
                    Node to{n.all, n.block < 0 ? int(i) : n.block, n.block < 0 ? w : n.way, n.block < 0 ? a : n.across};
                    Block& b = to.all[i];
                    do {
                        (a ? b.col : b.row) += w;
                    } while (canStep(to.all, i, w, a));
                    if (goalIn(to.all)) {
                        block = to.block;
                        way = to.way;
                        across = to.across;
                        return true;
                    }
                    const std::string k = key(to.all);
                    if (seen.count(k)) continue;
                    seen[k] = true;
                    next.push_back(std::move(to));
                }
            }
        }
        now.swap(next);
    }
    return false;
}

void BeadThreadPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    sceneFact(out, solved_);
    flagFact(out, rightFlag_);
}

bool BeadThreadPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    e.setFlag(rightFlag_);
    e.changeScene(solved_);
    finish();
    return true;
}

void GridMapPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool GridMapPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next", a click toward the record's first answer: the piece in hand put on its cell; else a piece on
// the map off its cell, or one in the tray, taken up.
bool GridMapPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name != "next" || state != State::Run || isSolved_ || answerCount_ < 1) return false;
    const Answer& a = answers_[0];
    if (held_ >= 0) return middlePoint(cellRect(true, a.row[size_t(held_)], a.col[size_t(held_)]), x, y);
    for (int32_t i = 0; i < count_; ++i) {
        const Piece& p = pieces_[size_t(i)];
        if (p.onMap && p.mapRow == a.row[size_t(i)] && p.mapCol == a.col[size_t(i)]) continue;
        if (p.onMap) return middlePoint(cellRect(true, p.mapRow, p.mapCol), x, y);
        if (p.inTray) return middlePoint(cellRect(false, p.trayRow, p.trayCol), x, y);
    }
    return false;
}

void MagicBoxPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
    for (const WayOut& w : ways_) {
        exitFacts(out, w);
    }
}

bool MagicBoxPuzzle::testSolve(Engine& e) { return solveFlagThenScene(e, solved_); }

// For tests: "next", a click toward the answer worked out from the record's own grid: a player's cell holding a
// number the answer does not want is emptied first, then the carried piece is put where the answer wants it.
// "cell:COLUMN:ROW" and "tray:INDEX" are those places themselves.
bool MagicBoxPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    if (name.rfind("cell:", 0) == 0) {
        int32_t c = 0, r = 0;
        if (std::sscanf(name.c_str() + 5, "%d:%d", &c, &r) != 2) return false;
        const auto n = board_.find({2 * c + 1, 2 * r + 1});
        return n != board_.end() && middle(n->second.place, x, y);
    }
    if (int asked = 0; numberAfter(name, "tray:", asked)) {
        const int32_t i = asked;
        return i >= 0 && size_t(i) < tray_.size() && middle(tray_[size_t(i)].place, x, y);
    }
    if (name != "next") return false;
    const std::map<Key, int32_t> answer = solve();
    if (answer.empty()) return false;
    if (carrying_) {
        for (const auto& [key, want] : answer) {
            if (want == carried_ && board_.at(key).value != want) return middle(board_.at(key).place, x, y);
        }
        for (const Piece& p : tray_) {
            if (!p.set()) return middle(p.place, x, y);
        }
        return false;
    }
    for (const auto& [key, want] : answer) {
        const Node& n = board_.at(key);
        if (n.set() && n.value != want) return middle(n.place, x, y);
    }
    for (const auto& [key, want] : answer) {
        if (board_.at(key).set()) continue;
        for (const Piece& p : tray_) {
            if (p.value == want) return middle(p.place, x, y);
        }
    }
    return false;
}

// For tests: "right", how many heads are marked right now.
std::string MagicBoxPuzzle::testText(const std::string& name) const {
    if (name != "right") return "";
    return std::to_string(std::count_if(heads_.begin(), heads_.end(), [](const Head& h) { return h.right; }));
}

bool MagicBoxPuzzle::middle(const Rect& r, int32_t& x, int32_t& y) {
    if (r.empty()) return false;
    middlePoint(r, x, y);
    return true;
}

// For tests: a number for every player's cell, from all the numbers in play, that makes every head right (empty
// if none does).
std::map<MagicBoxPuzzle::Key, int32_t> MagicBoxPuzzle::solve() const {
    std::vector<Key> open;
    std::vector<int32_t> values;
    for (const auto& [key, n] : board_) {
        if (!n.players) continue;
        open.push_back(key);
        if (n.set()) values.push_back(n.value);
    }
    for (const Piece& p : tray_) {
        if (p.set()) values.push_back(p.value);
    }
    if (carrying_) values.push_back(carried_);
    if (open.empty() || values.size() < open.size()) return {};
    std::map<Key, Node> board = board_;
    std::vector<Head> heads = heads_;
    std::vector<bool> used(values.size(), false);
    std::function<bool(size_t)> fill = [&](size_t i) -> bool {
        if (i == open.size()) {
            flagBlocks(board, columns_ / blockColumns_, rows_ / blockRows_, blockColumns_, blockRows_);
            walkAll(heads, board);
            for (auto& [key, n] : board) n.doubled = false;
            for (const Head& h : heads) {
                if (!h.right) return false;
            }
            return true;
        }
        std::vector<int32_t> tried;
        for (size_t v = 0; v < values.size(); ++v) {
            if (used[v] || std::find(tried.begin(), tried.end(), values[v]) != tried.end()) continue;
            tried.push_back(values[v]);
            board.at(open[i]).value = values[v];
            // (A line whose players' cells are all filled is checked at once, with no block flags.)
            walkAll(heads, board);
            const bool fits = std::none_of(heads.begin(), heads.end(), [](const Head& h) { return h.wrong; });
            if (fits) {
                used[v] = true;
                if (fill(i + 1)) return true;
                used[v] = false;
            }
        }
        board.at(open[i]).value = 0;
        return false;
    };
    for (const Key& k : open) board.at(k).value = 0;
    for (auto& [key, n] : board) n.doubled = false;
    if (!fill(0)) return {};
    std::map<Key, int32_t> out;
    for (const Key& k : open) out[k] = board.at(k).value;
    return out;
}

void MagicBoxPuzzle::walkAll(std::vector<Head>& heads, const std::map<Key, Node>& board) const {
    int32_t dx = 1, dy = 0;
    for (Head& h : heads) walk(h, board, boardWidth_, boardHeight_, dx, dy);
}

void NecklacePuzzle::facts(std::vector<Fact>& out) const {
    // (Solving needs, of each shell the designs want, so many in the box: tests of the values that count them.)
    std::map<int, int> wanted;
    for (const Strand& s : strands_) {
        for (uint16_t d : s.design) ++wanted[int(d)];
    }
    std::string needs;
    for (const auto& [value, n] : wanted) {
        if (value == kNoTableIndex) continue;
        needs += (needs.empty() ? "v" : "&v") + std::to_string(value) + ">=" + std::to_string(n);
    }
    sceneFact(out, solved_, needs);
    const uint16_t away = unsolved_.scene != kNoScene ? unsolved_.scene : way_.change.scene;
    if (away != kNoScene) out.push_back({'s', away, 1, "exit"});
    flagFact(out, way_.flag, "exit");
}

bool NecklacePuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    solvedNow_ = true;
    if (solved_.scene != kNoScene) e.changeScene(solved_);
    finish();
    return true;
}

// For tests: "next", a click toward every strand's design (a shell strung wrong is taken off first).
bool NecklacePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name != "next" || state != State::Run || solvedNow_ || !engine_ || falling_ >= 0) return false;
    const Engine& e = *engine_;
    if (!canFinish(e)) return false;  // (shells are not strung that cannot all be: a necklace left
                                      // unfinished may keep them)
    if (carried_ >= 0) {
        const int16_t value = shells_[size_t(carried_)].value;
        for (const Strand& s : strands_) {
            const size_t at = rightSoFar(s);
            if (at == s.placed.size() && at < s.design.size() && s.design[s.design.size() - 1 - at] == uint16_t(value)) {
                return middle(s.needle, x, y);
            }
        }
        return outsideEverything(e, x, y);  // not wanted now: back into the box
    }
    for (const Strand& s : strands_) {
        if (rightSoFar(s) < s.placed.size()) return middle(s.grabTop ? s.placed.back().at : s.needle, x, y);
    }
    for (const Strand& s : strands_) {
        const size_t at = s.placed.size();
        if (at >= s.design.size()) continue;
        const int16_t want = int16_t(s.design[s.design.size() - 1 - at]);
        for (const Shell& shell : shells_) {
            if (shell.value == want && count(e, shell) > 0) return middle(shell.box, x, y);
        }
    }
    return false;
}

bool NecklacePuzzle::middle(const Rect& r, int32_t& x, int32_t& y) {
    middlePoint(r, x, y);
    return true;
}

// How many shells from the bottom are as the design wants them.
// For tests: whether the box, with the shell carried and those strung right so far, holds every shell the designs
// still want.
bool NecklacePuzzle::canFinish(const Engine& e) const {
    std::map<int, int> short_;
    for (const Strand& s : strands_) {
        const size_t right = rightSoFar(s);
        for (size_t j = right; j < s.design.size(); ++j) ++short_[int(s.design[s.design.size() - 1 - j])];
        // (wrong ones come back)
        for (size_t j = right; j < s.placed.size(); ++j) --short_[int(shells_[size_t(s.placed[j].shell)].value)];
    }
    if (carried_ >= 0) --short_[int(shells_[size_t(carried_)].value)];
    for (const auto& [value, n] : short_) {
        if (n <= 0) continue;
        int have = 0;
        for (const Shell& shell : shells_) {
            if (shell.value == value) {
                have = count(e, shell);
                break;
            }
        }
        if (have < n) return false;
    }
    return true;
}

bool NecklacePuzzle::outsideEverything(const Engine& e, int32_t& x, int32_t& y) const {
    for (int32_t py = 4; py < 380; py += 8) {
        for (int32_t px = 4; px < 636; px += 8) {
            const Hover h = hover(e, px, py);
            bool onNeedle = false;
            for (const Strand& s : strands_) onNeedle = onNeedle || s.needle.contains(px, py);
            if (h.strand < 0 && h.shell < 0 && !onNeedle && !way_.area.contains(px, py)) {
                x = px;
                y = py;
                return true;
            }
        }
    }
    return false;
}

size_t NecklacePuzzle::rightSoFar(const Strand& s) const {
    size_t j = 0;
    while (j < s.placed.size() && j < s.design.size() &&
           shells_[size_t(s.placed[j].shell)].value == int16_t(s.design[s.design.size() - 1 - j])) {
        ++j;
    }
    return j;
}

void RowMatchPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

bool RowMatchPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    solve(e);
    return true;
}

// For tests: "next" is the next click on the shortest way to the answer.
bool RowMatchPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "next") return false;
    const Rect* r = nextClick();
    if (!r) return false;
    middlePoint(*r, x, y);
    return true;
}

const Rect* RowMatchPuzzle::nextClick() const {
    std::map<BoardState, int> firstMove;
    std::vector<BoardState> frontier{now_};
    firstMove[now_] = -1;
    for (size_t depth = 0; depth < 40 && !frontier.empty() && firstMove.size() < 200000; ++depth) {
        std::vector<BoardState> next;
        for (const BoardState& s : frontier) {
            for (int m : movesIn(s)) {
                BoardState t = s;
                apply(t, m);
                if (firstMove.count(t)) continue;
                const int first = firstMove[s] < 0 ? m : firstMove[s];
                firstMove[t] = first;
                if (solvedIn(t)) return rectOf(first);
                next.push_back(t);
            }
        }
        frontier = std::move(next);
    }
    return nullptr;
}

std::vector<int> RowMatchPuzzle::movesIn(const BoardState& s) const {
    std::vector<int> out;
    if (s.held != kNone) {
        for (size_t i = 0; i < columns_.size(); ++i) out.push_back(kPush + int(i));
        if (s.side == kNone) out.push_back(kPutSide);
    } else {
        for (size_t i = 0; i < columns_.size(); ++i) {
            if (s.below[i] != kNone) out.push_back(kTakeBelow + int(i));
        }
        if (s.side != kNone) out.push_back(kTakeSide);
    }
    return out;
}

const Rect* RowMatchPuzzle::rectOf(int move) const {
    if (move == kPutSide || move == kTakeSide) return &side_;
    if (move >= kTakeBelow) return &columns_[size_t(move - kTakeBelow)].below;
    return &columns_[size_t(move - kPush)].above;
}

void SliderPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool SliderPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    e.forgetText(kStore);
    solved_.apply(e);
    finish();
    return true;
}

// The sum, over every tile, of the rows and columns between its cell and the cell the answer gives it.
int SliderPuzzle::distanceOf(const std::array<int16_t, 36>& board) const {
    int sum = 0;
    for (int cell = 0; cell < 36; ++cell) {
        const int16_t v = board[size_t(cell)];
        if (v == kGap || v < 0 || cell / 6 >= height_ || cell % 6 >= width_) continue;
        for (int want = 0; want < 36; ++want) {
            if (correct_[size_t(want)] != v || want / 6 >= height_ || want % 6 >= width_) continue;
            sum += std::abs(want / 6 - cell / 6) + std::abs(want % 6 - cell % 6);
            break;
        }
    }
    return sum;
}

// A depth-first search within a bound (iterative deepening on the distance above): the cells to click, in order.
bool SliderPuzzle::planFrom(std::array<int16_t, 36> board, int cameFrom, int budget, int& used, std::vector<int>& path) const {
    const int h = distanceOf(board);
    if (h == 0) return true;
    if (int(path.size()) + h > budget || ++used > 3000000) return false;
    int g = -1;
    for (int cell = 0; cell < 36; ++cell) {
        if (board[size_t(cell)] == kGap && cell / 6 < height_ && cell % 6 < width_) g = cell;
    }
    if (g < 0) return false;
    const int r = g / 6, c = g % 6;
    const int around[4][2] = {{r, c + 1}, {r, c - 1}, {r + 1, c}, {r - 1, c}};
    for (const auto& n : around) {
        if (n[0] < 0 || n[1] < 0 || n[0] >= height_ || n[1] >= width_) continue;
        const int cell = n[0] * 6 + n[1];
        if (cell == cameFrom) continue;
        std::swap(board[size_t(cell)], board[size_t(g)]);
        path.push_back(cell);
        if (planFrom(board, g, budget, used, path)) return true;
        path.pop_back();
        std::swap(board[size_t(cell)], board[size_t(g)]);
    }
    return false;
}

// For tests: "next" is the next tile to click on a shortest way to the answer.
bool SliderPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || stage_ != Stage::Open || name != "next") return false;
    if (testPlan_.empty() || testPlanBoard_ != board_) {
        testPlan_.clear();
        std::vector<int> path;
        int used = 0;
        for (int budget = distanceOf(board_); budget <= 120 && used <= 3000000; budget += 2) {
            path.clear();
            if (planFrom(board_, -1, budget, used, path)) {
                testPlan_ = path;
                break;
            }
        }
        if (testPlan_.empty()) return false;
        testPlanBoard_ = board_;
    }
    const int cell = testPlan_.front();
    // (The plan is kept while the board goes as it says: the board after this click is the one the next asks from.)
    testPlan_.erase(testPlan_.begin());
    std::array<int16_t, 36> after = board_;
    for (int g = 0; g < 36; ++g) {
        if (after[size_t(g)] != kGap) continue;
        std::swap(after[size_t(g)], after[size_t(cell)]);
        break;
    }
    testPlanBoard_ = after;
    middlePoint(dests_[size_t(cell)], x, y);
    return true;
}

void TangramPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool TangramPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// The answer found by covering the shape a pixel at a time: the first pixel of the shape not yet covered (row by row)
// is taken by some solid pixel of some unused tile in some turn, the tile lying on uncovered pixels of the shape but for
// a few at its edges that fall off the shape or outside its bounds; so on until every pixel is covered once.
bool TangramPuzzle::placeFrom(std::vector<int32_t>& counts, std::vector<Placing>& out, size_t& tries, int32_t spare) const {
    size_t first = counts.size();
    for (size_t i = 0; i < counts.size(); ++i) {
        if (onShape_[i] && counts[i] == 0) {
            first = i;
            break;
        }
    }
    if (first == counts.size()) return true;
    const int32_t px = int32_t(first % size_t(maskW_)), py = int32_t(first / size_t(maskW_));
    for (size_t k = 0; k < tiles_.size(); ++k) {
        if (out[k].used) continue;
        for (int turn = 0; turn < 4; ++turn) {
            const Surface& s = *tiles_[k].faces[size_t(turn)];
            int32_t area = 0;
            std::vector<std::pair<int32_t, int32_t>> leading;
            for (int32_t y = 0; y < s.height; ++y) {
                for (int32_t x = 0; x < s.width; ++x) {
                    if (!solid(s, x, y)) continue;
                    ++area;
                    leading.emplace_back(x, y);
                }
            }
            for (const auto& [fx, fy] : leading) {
                if (++tries > 20000000) return false;
                const int32_t ox = px - fx, oy = py - fy;  // (the face's corner within the shape's bounds)
                int32_t off = 0;
                bool ok = true;
                for (int32_t y = 0; y < s.height && ok; ++y) {
                    for (int32_t x = 0; x < s.width; ++x) {
                        if (!solid(s, x, y)) continue;
                        const int32_t mx = ox + x, my = oy + y;
                        const bool inside = mx >= 0 && my >= 0 && mx < maskW_ && my < maskH_;
                        const size_t i = inside ? size_t(my) * size_t(maskW_) + size_t(mx) : 0;
                        if (!inside || !onShape_[i]) {
                            if (++off > spare) { ok = false; break; }
                            continue;
                        }
                        if (counts[i] != 0) { ok = false; break; }
                    }
                }
                if (!ok) continue;
                const auto mark = [&](int by) {
                    for (int32_t y = 0; y < s.height; ++y) {
                        for (int32_t x = 0; x < s.width; ++x) {
                            const int32_t mx = ox + x, my = oy + y;
                            if (!solid(s, x, y) || mx < 0 || my < 0 || mx >= maskW_ || my >= maskH_) continue;
                            const size_t i = size_t(my) * size_t(maskW_) + size_t(mx);
                            if (onShape_[i]) counts[i] += by;
                        }
                    }
                };
                mark(1);
                out[k] = {turn, bounds_.left + ox, bounds_.top + oy, true};
                if (placeFrom(counts, out, tries, spare - off)) return true;
                out[k] = Placing{};
                mark(-1);
            }
        }
    }
    return false;
}

// For tests: "next" is where to click next on the way to the answer (a tile to take up, or where the tile in hand goes
// down); "unturned" where to click with the other button while the tile in hand is not yet turned as the answer has it.
bool TangramPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || solvedNow_ || (name != "next" && name != "unturned")) return false;
    if (!testPlanned_) {
        testPlanned_ = true;
        std::vector<int32_t> counts(mask_.size(), 0);
        std::vector<Placing> out(tiles_.size());
        size_t tries = 0;
        // (The pixels of the tiles that may lie off the shape, or outside its bounds, in all: what the tiles have more
        // than the shape, every tile being laid.)
        int32_t area = 0, shape = 0;
        for (const Tile& t : tiles_) {
            const Surface& s = *t.faces[0];
            for (int32_t y = 0; y < s.height; ++y) {
                for (int32_t x = 0; x < s.width; ++x) area += solid(s, x, y) ? 1 : 0;
            }
        }
        for (bool on : onShape_) shape += on ? 1 : 0;
        if (placeFrom(counts, out, tries, std::max(area - shape, 0))) testPlan_ = out;
    }
    if (testPlan_.size() != tiles_.size()) return false;
    if (held_ >= 0) {
        const Tile& t = tiles_[size_t(held_)];
        const Placing& p = testPlan_[size_t(held_)];
        if (!p.used) return false;
        if (name == "unturned") {
            if (t.turn == p.turn) return false;
            x = t.at.left + t.at.width() / 2;
            y = t.at.top + t.at.height() / 2;
            return true;
        }
        if (t.turn != p.turn) return false;
        x = p.left + t.at.width() / 2;
        y = p.top + t.at.height() / 2;
        return true;
    }
    if (name != "next") return false;
    for (size_t k = 0; k < tiles_.size(); ++k) {
        const Placing& p = testPlan_[k];
        const Tile& t = tiles_[k];
        if (!p.used || (t.turn == p.turn && t.at.left == p.left && t.at.top == p.top)) continue;
        const Surface& s = *t.faces[size_t(t.turn)];
        for (int32_t sy = 0; sy < s.height; ++sy) {
            for (int32_t sx = 0; sx < s.width; ++sx) {
                if (!solid(s, sx, sy) || topAt(t.at.left + sx, t.at.top + sy) != int(k)) continue;
                x = t.at.left + sx;
                y = t.at.top + sy;
                return true;
            }
        }
    }
    return false;
}

void CollisionPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool CollisionPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// "pieceNleft", "pieceNright", "pieceNup", "pieceNdown": where to click to push piece N (from 1) that way.
bool CollisionPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    int asked = 0;
    if (!numberAfter(name, "piece", asked)) return false;
    const size_t n = size_t(asked);
    if (n < 1 || n > at_.size()) return false;
    const int32_t left = cellLeft(at_[n - 1].col), top = cellTop(at_[n - 1].row);
    x = left + cellW_ / 2;
    y = top + cellH_ / 2;
    if (name.find("left") != std::string::npos) x = left + cellW_ / 8;
    else if (name.find("right") != std::string::npos) x = left + cellW_ - cellW_ / 8;
    else if (name.find("up") != std::string::npos) y = top + cellH_ / 4;
    else if (name.find("down") != std::string::npos) y = top + cellH_ - cellH_ / 4;
    else return false;
    return true;
}

// "board": where every piece is, as "row,col" pairs separated by spaces.
std::string CollisionPuzzle::testText(const std::string& name) const {
    if (name != "board") return "";
    std::string out;
    for (const Place& p : at_) out += (out.empty() ? "" : " ") + std::to_string(p.row) + "," + std::to_string(p.col);
    return out;
}

void ViewAssemblyPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
    // (The cube's solve goes to the scene of the view it was solved in: those of views 0 to 2 as well.)
    if (cube_) {
        for (uint16_t scene : viewScenes_) {
            if (scene != kNoScene) out.push_back({'s', scene, 1, ""});
        }
    }
}

bool ViewAssemblyPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next", the click toward placing the next piece: the piece to take (the vessel: the lowest unplaced one of
// the layer open; the cube: in order), then a turn toward the view it is placed in, then its place; "exit", the way
// out.
bool ViewAssemblyPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || stage_ != Stage::Open) return false;
    const Rect* r = nullptr;
    if (name == "exit") {
        r = &exitSpot_;
    } else if (name == "next") {
        if (held_ < 0) {
            for (size_t i = 0; i < pieces_.size() && !r; ++i) {
                if (!pieces_[i].placed && (cube_ || pieces_[i].layer == layer_)) r = &pieces_[i].start;
            }
        } else if (offered() && (cube_ || view_ == pieces_[size_t(held_)].view)) {
            middlePoint(placeSpot(), x, y);
            return true;
        } else {
            r = &turnArea_[1];
        }
    }
    return middlePoint(r, x, y);
}

void TowerPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    sceneFact(out, solvedChange_);
    flagFact(out, solvedFlag_);
}

bool TowerPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    e.forgetRemembered(kStore);
    e.setFlag(solvedFlag_);
    e.changeScene(solvedChange_);
    finish();
    return true;
}

// For tests: "pole:N", pole N's place; "exit", the way out.
bool TowerPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const Rect* r = nullptr;
    if (name == "exit") r = &exitSpot_;
    else if (int i = 0; numberAfter(name, "pole:", i) && i >= 0 && i < 3) r = &poles_[size_t(i)];
    return middlePoint(r, x, y);
}

// For tests: "rings", how many rings the board has; "start", the pole they start on.
std::string TowerPuzzle::testText(const std::string& name) const {
    if (name == "rings") return std::to_string(count_);
    if (name == "start") return std::to_string(startPole_);
    return "";
}

}  // namespace
}  // namespace krol::game
