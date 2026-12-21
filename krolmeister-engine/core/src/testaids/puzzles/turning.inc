// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/turning.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void TurningPuzzle::facts(std::vector<Fact>& out) const {
    // (A record with no way-out area is never left by its way out: game 4's shed levers.)
    if (!exitSpot_.empty()) exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool TurningPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

bool TurningPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    // ("next": the piece to turn now on a shortest run of turns to the right faces, found by trying turns
    // outwards from how the pieces stand, a piece's turn taking its linked pieces with it. Nothing while a
    // piece is turning.)
    if (name == "next" && state == State::Run && turning_ == -1 && order_ != correct_ && !spots_.empty()) {
        const auto turned = [&](std::vector<uint16_t> order, size_t piece) {
            const auto advance = [&](size_t i) {
                if (++order[i] >= faces_) order[i] = 0;
            };
            advance(piece);
            for (uint16_t link : links_[piece]) {
                if (link >= 1 && size_t(link - 1) < order.size()) advance(size_t(link - 1));
            }
            return order;
        };
        std::map<std::vector<uint16_t>, int> first;  // how the pieces stand -> the first
                                                     // piece turned on the way there
        std::vector<std::vector<uint16_t>> open{order_};
        first[order_] = -1;
        int pick = -1;
        for (size_t at = 0; at < open.size() && pick < 0 && first.size() < 200000; ++at) {
            const std::vector<uint16_t> here = open[at];
            const int came = first[here];
            for (size_t piece = 0; piece < spots_.size() && piece < links_.size() && piece < here.size(); ++piece) {
                std::vector<uint16_t> next = turned(here, piece);
                if (first.count(next)) continue;
                first[next] = came < 0 ? int(piece) : came;
                if (next == correct_) {
                    pick = first[next];
                    break;
                }
                open.push_back(std::move(next));
            }
        }
        // (Too many ways the pieces stand for that search, as eight pieces of six faces: turns add up whatever
        // their order, so every count of turns per piece is tried until one brings each piece to its face, and
        // a piece with turns still to take is the one to turn.)
        const size_t n = std::min({spots_.size(), links_.size(), order_.size()});
        double ways = 1;
        for (size_t i = 0; i < n; ++i) ways *= faces_;
        if (pick < 0 && n > 0 && ways <= 3e7) {
            std::vector<uint16_t> clicks(n, 0);
            for (bool more = true; more && pick < 0;) {
                std::vector<uint32_t> at(order_.begin(), order_.begin() + std::ptrdiff_t(n));
                for (size_t i = 0; i < n; ++i) {
                    at[i] += clicks[i];
                    for (uint16_t link : links_[i]) {
                        if (link >= 1 && size_t(link - 1) < n) at[size_t(link - 1)] += clicks[i];
                    }
                }
                bool right = true;
                for (size_t i = 0; i < n && right; ++i) right = at[i] % faces_ == correct_[i];
                if (right) {
                    for (size_t i = 0; i < n && pick < 0; ++i) {
                        if (clicks[i] != 0) pick = int(i);
                    }
                }
                more = false;
                for (size_t i = 0; i < n; ++i) {
                    if (++clicks[i] < faces_) {
                        more = true;
                        break;
                    }
                    clicks[i] = 0;
                }
            }
        }
        if (pick < 0) return false;
        middlePoint(spots_[size_t(pick)], x, y);
        return true;
    }
    return false;
}

// How many times to click each of a set of pieces so that each shows the face wanted, where a click turns the piece
// clicked and the pieces it lists on by one face each, and each piece has a number of faces that is a power of two.
// `need` is how many faces on each piece must still go. Each piece's turns are then a sum of clicks, counted round
// its faces: a set of equations solved together, modulo the largest number of faces (every equation scaled up to it),
// by elimination that takes as its pivot the entry least divisible by two, so that what is left over on each row
// divides as it must. Returns the clicks for each piece (each below the largest number of faces), or nothing if no
// clicks bring every piece to its face.
std::vector<int> solveTurns(const std::vector<int>& faces, const std::vector<std::vector<int>>& links, const std::vector<int>& need) {
    const size_t n = faces.size();
    int modulus = 1;
    for (int f : faces) {
        if (f <= 0 || (f & (f - 1)) != 0) return {};
        modulus = std::max(modulus, f);
    }
    const auto low = [&](int v) { v = ((v % modulus) + modulus) % modulus; int k = 0; if (v == 0) return 64; while ((v & 1) == 0) { v >>= 1; ++k; } return k; };
    const auto mod = [&](long v) { return int(((v % modulus) + modulus) % modulus); };
    std::vector<std::vector<int>> a(n, std::vector<int>(n + 1, 0));
    for (size_t j = 0; j < n; ++j) a[j][j] += 1;
    for (size_t i = 0; i < n; ++i) {
        for (int j : links[i]) {
            if (j >= 0 && size_t(j) < n) a[size_t(j)][i] += 1;
        }
    }
    for (size_t j = 0; j < n; ++j) {
        const int scale = modulus / faces[j];
        for (size_t i = 0; i < n; ++i) a[j][i] = mod(long(a[j][i]) * scale);
        a[j][n] = mod(long(need[j]) * scale);
    }
    std::vector<int> pivotOf(n, -1);  // (for each column, the row that pivots on it)
    std::vector<bool> usedRow(n, false);
    while (true) {
        int bestRow = -1, bestCol = -1, best = 64;
        for (size_t r = 0; r < n; ++r) {
            if (usedRow[r]) continue;
            for (size_t c = 0; c < n; ++c) {
                if (pivotOf[c] >= 0) continue;
                const int v = low(a[r][c]);
                if (v < best) best = v, bestRow = int(r), bestCol = int(c);
            }
        }
        if (bestRow < 0) break;
        // The pivot made a power of two by its odd part's inverse.
        int odd = a[size_t(bestRow)][size_t(bestCol)] >> best, inverse = 1;
        for (int k = 0; k < 6; ++k) inverse = mod(long(inverse) * (2 - long(odd) * inverse));
        for (int& x : a[size_t(bestRow)]) x = mod(long(x) * inverse);
        for (size_t r = 0; r < n; ++r) {
            if (r == size_t(bestRow) || a[r][size_t(bestCol)] == 0) continue;
            const long times = a[r][size_t(bestCol)] >> best;
            for (size_t c = 0; c <= n; ++c) a[r][c] = mod(a[r][c] - times * a[size_t(bestRow)][c]);
        }
        usedRow[size_t(bestRow)] = true;
        pivotOf[size_t(bestCol)] = bestRow;
    }
    for (size_t r = 0; r < n; ++r) {
        if (!usedRow[r] && a[r][n] != 0) return {};
    }
    std::vector<int> clicks(n, 0);  // (the pieces not pivoted on are left unclicked)
    for (size_t c = 0; c < n; ++c) {
        if (pivotOf[c] < 0) continue;
        const std::vector<int>& row = a[size_t(pivotOf[c])];
        const int v = low(row[c]);
        if (v >= 64) continue;
        if (row[n] % (1 << v) != 0) return {};
        clicks[c] = mod(row[n] >> v);
    }
    return clicks;
}

void MultiAnswerTurningPuzzle::facts(std::vector<Fact>& out) const {
    exits_.facts(out);
    outcomeFacts(out, solved_);
    flagFact(out, firstTurnFlag_);
    for (const Outcome& o : outcomes_) {
        outcomeFacts(out, o);
    }
}

bool MultiAnswerTurningPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is a piece to click on the way to an answer (worked out afresh from the faces showing);
// "exit" the way out.
bool MultiAnswerTurningPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    Rect r;
    if (name == "exit") {
        if (exits_.empty()) return false;
        r = exits_[0].area;
    } else if (name == "next" && state == State::Run && !isSolved_ && turning_ < 0) {
        const int piece = nextPiece();
        if (piece < 0) return false;
        r = pieces_[size_t(piece)].hit;
    } else {
        return false;
    }
    middlePoint(r, x, y);
    return !r.empty();
}

// The first piece to click toward whichever answer takes the fewest clicks.
int MultiAnswerTurningPuzzle::nextPiece() const {
    std::vector<int> f, best;
    std::vector<std::vector<int>> links;
    for (const Piece& p : pieces_) f.push_back(faces(p)), links.push_back(p.links);
    int fewest = -1;
    for (size_t a = 0; a < answerCount(); a += outcomePerAnswer_ ? 1 : 2) {  // (as the solved check looks)
        std::vector<int> need;
        bool possible = true;
        for (const Piece& p : pieces_) {
            if (a >= p.answers.size() || p.answers[a] == 0xffff) {
                possible = false;
                break;
            }
            need.push_back(((int(p.answers[a]) - p.face) % faces(p) + faces(p)) % faces(p));
        }
        if (!possible) continue;
        const std::vector<int> clicks = solveTurns(f, links, need);
        if (clicks.empty()) continue;
        int all = 0;
        for (int c : clicks) all += c;
        if (fewest < 0 || all < fewest) fewest = all, best = clicks;
    }
    for (size_t i = 0; i < best.size(); ++i) {
        if (best[i] > 0) return int(i);
    }
    return -1;
}

void TurningFlagsPuzzle::facts(std::vector<Fact>& out) const {
    for (const Answer& a : answers_) {
        // (An answer of all its tiles holds only with each of them enabled: under the flags that enable them.)
        std::string when;
        for (const auto& [n, want] : a.states) {
            const auto t = tiles_.find(n);
            if (!a.all || t == tiles_.end() || t->second.enable == 0xFFFF) continue;
            when += (when.empty() ? "f" : "&f") + std::to_string(t->second.enable) + "=1";
        }
        flagFact(out, a.flag, when);
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: every answer's tiles put at its states and its flag written as shown, as a turn ending there would
// write it (the tiles taken as enabled: the flags that enable them are other records' doing). The puzzle runs on,
// as it does once solved.
bool TurningFlagsPuzzle::testSolve(Engine& e) {
    if (state != State::Run || answers_.empty()) return false;
    for (const Answer& a : answers_) {
        for (const auto& [n, want] : a.states) {
            const auto t = tiles_.find(n);
            if (t != tiles_.end()) t->second.at = t->second.states.empty() ? 0 : want % t->second.states.size();
        }
        if (a.flag.label != kNoFlag) e.setFlag(a.flag);
    }
    return true;
}

// For tests and the self-play aid: "next" is a click on an enabled tile of the first answer not yet shown that
// is not at its state (a tile with others linked to it only where nothing simpler is left); "exit", "exit:N" the
// ways out. The text "tiles" is each tile's state.
bool TurningFlagsPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    const Rect* r = nullptr;
    if (name == "next" && engine_ && !turning()) {
        r = nextClick(*engine_);
    } else {
        r = wayOutNamed(name, exits_);
    }
    return middlePoint(r, x, y);
}

std::string TurningFlagsPuzzle::testText(const std::string& name) const {
    // ("answers": each answer's flag and value, "all" or "any", and the states it wants.)
    if (name == "answers") {
        std::string out;
        for (const Answer& a : answers_) {
            out += (out.empty() ? "" : "; ") + std::string("f") + std::to_string(a.flag.label) + "=" + std::to_string(a.flag.value) + (a.all ? " all" : " any");
            for (const auto& [n, want] : a.states) out += " " + n + "=" + std::to_string(want);
        }
        return out;
    }
    if (name == "enabled") {
        std::string out;
        for (const auto& [n, t] : tiles_) out += (out.empty() ? "" : " ") + n + "=" + std::to_string(t.enable) + "/" + std::to_string(t.states.size());
        return out;
    }
    if (name != "tiles") return "";
    std::string out;
    for (const auto& [n, t] : tiles_) out += (out.empty() ? "" : " ") + n + "=" + std::to_string(t.at);
    return out;
}

const Rect* TurningFlagsPuzzle::nextClick(const Engine& e) const {
    for (const Answer& a : answers_) {
        if (a.flag.label == kNoFlag || e.flag(a.flag.label, a.flag.value)) continue;
        if (const Rect* r = fewestClicks(e, a)) return r;
        const Rect* linked = nullptr;
        for (const auto& [n, want] : a.states) {
            const auto t = tiles_.find(n);
            if (t == tiles_.end() || !enabled(e, t->second) || t->second.at == want) continue;
            if (t->second.linked.empty()) return &t->second.place;
            if (!linked) linked = &t->second.place;
        }
        if (linked) return linked;
    }
    return nullptr;
}

// (The first click of the fewest that bring the answer about, found by going through the tiles' states a click
// at a time from where they stand (a tile and those linked to it each step on): a click on a tile not at its state
// can turn another out of its own, as game 17's 4450 needs. Nothing where there are too many
// states to go through, or no way.)
const Rect* TurningFlagsPuzzle::fewestClicks(const Engine& e, const Answer& a) const {
    std::vector<const Tile*> order;
    std::map<std::string, size_t> at;
    for (const auto& [n, t] : tiles_) {
        at[n] = order.size();
        order.push_back(&t);
    }
    std::vector<std::vector<size_t>> turns(order.size());  // what a click on each tile steps on
    size_t i = 0;
    for (const auto& [n, t] : tiles_) {
        turns[i].push_back(i);
        for (const std::string& l : t.linked) {
            const auto f = at.find(l);
            if (f != at.end() && f->second != i) turns[i].push_back(f->second);
        }
        ++i;
    }
    const auto holds = [&](const std::string& s) {
        bool result = a.all;
        for (const auto& [n, want] : a.states) {
            const auto f = at.find(n);
            const bool match = f != at.end() && size_t(uint8_t(s[f->second])) == want && enabled(e, *order[f->second]);
            result = a.all ? result && match : result || match;
        }
        return result;
    };
    std::string start(order.size(), '\0');
    for (size_t k = 0; k < order.size(); ++k) start[k] = char(order[k]->at);
    if (holds(start)) return nullptr;
    std::map<std::string, int> first;  // each state seen, and the first click on the way to it
    std::deque<std::string> queue{start};
    first[start] = -1;
    while (!queue.empty() && first.size() < 400000) {
        const std::string s = queue.front();
        queue.pop_front();
        for (size_t k = 0; k < order.size(); ++k) {
            if (!enabled(e, *order[k])) continue;
            std::string next = s;
            for (size_t j : turns[k]) {
                const size_t count = order[j]->states.size();
                if (count > 0) next[j] = char((uint8_t(next[j]) + 1) % count);
            }
            if (first.count(next)) continue;
            const int click = first[s] < 0 ? int(k) : first[s];
            first[next] = click;
            if (holds(next)) return &order[size_t(click)]->place;
            queue.push_back(next);
        }
    }
    return nullptr;
}

}  // namespace
}  // namespace krol::game
