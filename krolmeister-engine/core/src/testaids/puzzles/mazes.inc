// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/mazes.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

#include <deque>

namespace krol::game {
namespace {

void MagnetMazePuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    if (solved_.change.scene != kNoScene) out.push_back({'s', solved_.change.scene, 1, "i" + std::to_string(item_) + "=1"});
    if (solved_.flag.label != kNoFlag) out.push_back({'f', solved_.flag.label, solved_.flag.value, "i" + std::to_string(item_) + "=1"});
}

bool MagnetMazePuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

std::string MagnetMazePuzzle::testText(const std::string& name) const { return name == "lead" ? leadInfo_ : ""; }

// For tests: "lead", where to hold the pointer: over the first piece not home while none is held (passing over it
// takes it up); with one held, a point a little way along a way for it, around the mask's walls, to its home.
bool MagnetMazePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name != "lead" || state != State::Run || stage_ != Stage::Play || !maskPicture_) return false;
    if (held_ < 0) {
        for (size_t i = 0; i < pieces_.size(); ++i) {
            if (pieces_[i].home) continue;
            const Rect r = pieceRect(i, pieces_[i].x, pieces_[i].y);
            x = (r.left + r.right) / 2;
            y = (r.top + r.bottom) / 2;
            return true;
        }
        return false;
    }
    constexpr int32_t kStep = 1;
    const size_t i = size_t(held_);
    const int32_t w = pieceArt_[i].width(), h = pieceArt_[i].height();
    const int32_t cols = maskPicture_->width / kStep + 1, rows = maskPicture_->height / kStep + 1;
    if (openFor_ != held_) {
        openCells_.assign(size_t(cols) * size_t(rows), 0);
        for (int32_t r = 0; r < rows; ++r) {
            for (int32_t c = 0; c < cols; ++c) openCells_[size_t(r) * size_t(cols) + size_t(c)] = hitsWall({c * kStep, r * kStep, c * kStep + w, r * kStep + h}) ? 0 : 1;
        }
        openFor_ = held_;
    }
    const auto cellOf = [&](double v) { return int32_t(std::lround(v / kStep)); };
    const int32_t c0 = std::clamp(cellOf(pieces_[i].x), 0, cols - 1), r0 = std::clamp(cellOf(pieces_[i].y), 0, rows - 1);
    const int32_t c1 = std::clamp(cellOf(homeAt_[i].left), 0, cols - 1), r1 = std::clamp(cellOf(homeAt_[i].top), 0, rows - 1);
    std::vector<int32_t> from(size_t(cols) * size_t(rows), -1);
    std::deque<int32_t> queue;
    const int32_t start = r0 * cols + c0;
    int32_t goal = r1 * cols + c1;
    // (Home is met where the piece overlaps the home rectangle: the first open place that does ends the search.)
    const Rect& home = homeAt_[i];
    const auto meets = [&](int32_t at) {
        const int32_t left = (at % cols) * kStep, top = (at / cols) * kStep;
        return left < home.right && home.left < left + w && top < home.bottom && home.top < top + h;
    };
    int32_t found = -1;
    from[size_t(start)] = start;
    queue.push_back(start);
    while (!queue.empty() && found < 0) {
        const int32_t at = queue.front();
        queue.pop_front();
        if (meets(at)) {
            found = at;
            break;
        }
        const int32_t r = at / cols, c = at % cols;
        for (const auto& [dr, dc] : {std::pair{0, 1}, std::pair{0, -1}, std::pair{1, 0}, std::pair{-1, 0}}) {
            const int32_t nr = r + dr, nc = c + dc;
            if (nr < 0 || nc < 0 || nr >= rows || nc >= cols) continue;
            const int32_t n = nr * cols + nc;
            if (from[size_t(n)] >= 0 || !openCells_[size_t(n)]) continue;
            from[size_t(n)] = at;
            queue.push_back(n);
        }
    }
    int32_t aim = goal;
    leadInfo_ = std::string("start ") + (openCells_[size_t(start)] ? "open" : "shut") + (found >= 0 ? ", way found" : ", no way");
    if (found >= 0) {
        goal = found;
        std::vector<int32_t> way;
        for (int32_t at = goal; at != start; at = from[size_t(at)]) way.push_back(at);
        aim = way.size() > 8 ? way[way.size() - 8] : goal;
    }
    x = (aim % cols) * kStep + w / 2;
    y = (aim / cols) * kStep + h / 2;
    return true;
}

void MazeChasePuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool MazeChasePuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next", the button for the first move of a shortest way to the exit that the pursuers do not
// catch (looked for over the states of all pieces); "reset" the reset button.
bool MazeChasePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    int b = -1;
    if (name == "reset") b = kReset;
    if (name == "next" && state == State::Run && !isSolved_ && frame_ < 0) b = firstMoveOut();
    if (b < 0) return false;
    const Rect r = inner(buttonAt_[size_t(b)]);
    middlePoint(r, x, y);
    return true;
}

// A shortest way out the pursuers cannot catch: a search over the places of all pieces, each move followed by
// the pursuers' steps. -1 if there is none from here.
int MazeChasePuzzle::firstMoveOut() const {
    struct Node {
        std::vector<Cell> at;
        int first = -1;
    };
    std::vector<Cell> start;
    for (const Piece& p : pieces_) start.push_back(p.at);
    const auto key = [](const std::vector<Cell>& at) {
        std::string k;
        for (const Cell& c : at) k += std::to_string(c.x) + "," + std::to_string(c.y) + ";";
        return k;
    };
    std::vector<Node> queue{{start, -1}};
    std::set<std::string> seen{key(start)};
    for (size_t q = 0; q < queue.size() && q < 20000; ++q) {
        for (int b = 0; b < 4; ++b) {
            std::vector<Cell> at = queue[q].at;
            if (!canMoveFrom(at, 0, kDirection[b])) continue;
            step(at[0], kDirection[b]);
            const int first = queue[q].first < 0 ? b : queue[q].first;
            if (at[0] == Cell{exitX_, exitY_}) return first;
            bool caught = false;
            for (size_t i = 1; i < at.size(); ++i) caught = caught || at[i] == at[0];
            for (size_t i = 1; i < at.size() && !caught; ++i) {
                chase(at, i);
                caught = at[i] == at[0];
            }
            if (caught || !seen.insert(key(at)).second) continue;
            queue.push_back({at, first});
        }
    }
    return -1;
}

void WolfCommandsPuzzle::facts(std::vector<Fact>& out) const {
    flagFact(out, given_);
}

// For tests: "command:NAME" (a command's button, by the command's name), "give" and "clear" (the panel's controls
// that send those actions), where they are on the screen.
bool WolfCommandsPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || !engine_) return false;
    if (name == "next") return nextClickPoint(x, y);
    const ndui::Control* found = nullptr;
    if (name.rfind("command:", 0) == 0) {
        for (const Command& c : commands_) {
            if (c.name == name.substr(8)) found = engine_->panels().control(c.film);
        }
    } else if (name == "give" || name == "clear") {
        for (const ndui::Panel& p : engine_->panels().all()) {
            if (!p.visible()) continue;
            for (const ndui::Control& c : p.children) {
                for (const ndui::Action& a : c.actions) {
                    if (a.victim == kHandler && a.type == (name == "give" ? ndui::kCommit : ndui::kSet)) found = &c;
                }
            }
        }
    }
    if (!found || !found->visible) return false;
    middlePoint(found->at, x, y);
    engine_->panelPointToGame(x, y);
    return true;
}

std::string WolfCommandsPuzzle::testText(const std::string& name) const {
    if (name != "commands") return "";
    std::string out;
    for (const std::string& f : list_) out += (out.empty() ? "" : " ") + f;
    return out;
}

// For the self-play aid: "next" is the next click toward giving the list that gets the wolf out of the maze that
// takes these commands (worked out on that maze as it stands): the list cleared if it does not begin that way,
// each command's button in turn, then the panel's giving.
bool WolfCommandsPuzzle::nextClickPoint(int32_t& x, int32_t& y) const {
    if (!engine_ || !done_ || sound_) return false;
    if (!solved_) {
        solved_ = true;
        answer_ = findAnswer(*engine_);
    }
    if (answer_.empty()) return false;
    const bool startsRight = list_.size() <= answer_.size() && std::equal(list_.begin(), list_.end(), answer_.begin());
    if (!list_.empty() && (!startsRight || justGiven_)) return testPoint("clear", x, y);
    if (list_.size() == answer_.size()) return testPoint("give", x, y);
    for (const Command& c : commands_) {
        if (c.film == answer_[list_.size()]) return testPoint("command:" + c.name, x, y);
    }
    return false;
}

// The maze that takes these commands (the scene record that takes lists under the same name), and the shortest
// list of these films that gets its wolf out.
std::vector<std::string> WolfCommandsPuzzle::findAnswer(Engine& e) const {
    std::vector<std::string> films;
    for (const Command& c : commands_) films.push_back(c.film);
    for (const std::string& entry : e.resources().names()) {
        if (entry.size() < 2 || entry[0] != 's' || !std::all_of(entry.begin() + 1, entry.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) continue;
        try {
            for (const Chunk& chunk : e.resources().chunksWithIncludes(entry)) {
                if (chunk.tag != "ACT" || chunk.data.size() < 0x32 || chunk.data[0x30] != 199) continue;
                const std::unique_ptr<Record> record = loadRecord(chunk.data, e);
                const auto* maze = dynamic_cast<const WolfMazePuzzle*>(record.get());
                if (maze && maze->listName() == listName_) return maze->solveFilms(e, films, most_);
            }
        } catch (const Error&) {
        }
    }
    return {};
}

void WolfMazePuzzle::facts(std::vector<Fact>& out) const {
    for (const SoundedEnding* o : {&exited_, &returned_}) {
        if (o->change.scene != kNoScene) out.push_back({'s', o->change.scene, 1, ""});
        if (o->flag.label != kNoFlag) out.push_back({'f', o->flag.label, o->flag.value, ""});
    }
    // (A switch is pawed only where the wolf can come next to it: the barricades it must pass on the way are
    // the flags its pawing waits for, the fewest that will do.)
    std::vector<Point> gates;
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const Kind k = at(x, y).kind;
            if ((k == HBarricade || k == VBarricade) && at(x, y).barricade.label != kNoFlag) gates.push_back({x, y});
        }
    }
    for (int sy = 0; sy < height_; ++sy) {
        for (int sx = 0; sx < width_; ++sx) {
            const Cell& c = at(sx, sy);
            if (c.kind != Switch || c.lever.label == kNoFlag) continue;
            std::string when;
            bool found = false;
            for (size_t size = 0; size <= gates.size() && size <= 3 && !found; ++size) {
                for (uint32_t mask = 0; mask < (1u << gates.size()) && !found; ++mask) {
                    size_t bits = 0;
                    for (uint32_t m = mask; m != 0; m &= m - 1) ++bits;
                    if (bits != size) continue;
                    if (!reachesNextTo({sx, sy}, gates, mask)) continue;
                    found = true;
                    for (size_t g = 0; g < gates.size(); ++g) {
                        if (!(mask & (1u << g))) continue;
                        const Flag& b = at(gates[g].x, gates[g].y).barricade;
                        when += (when.empty() ? "" : "&") + std::string("2:") + std::to_string(b.label) + ":" + std::to_string(b.value);
                    }
                }
            }
            out.push_back({'f', c.lever.label, c.lever.value, when});
        }
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

bool WolfMazePuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    end(e, exited_);
    return true;
}

// For tests: "wolf" (its square, heading and what it is doing), "lit" (the lights lit), "busy" ("1" while the wolf
// still has commands to carry out or is on the move, for the self-play aid to wait on).
std::string WolfMazePuzzle::testText(const std::string& name) const {
    if (name == "busy") return state == State::Run && (running_ || backing_ || jumping_ || !commands_.empty()) ? "1" : "";
    if (name == "wolf") {
        return std::to_string(wolf_.x) + "," + std::to_string(wolf_.y) + " " + std::to_string(heading_ * 45) +
               (running_ ? " running" : backing_ ? " backing" : " still") + " left " + std::to_string(commands_.size());
    }
    if (name == "lit") {
        std::string out;
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                if (at(x, y).kind == Light && at(x, y).visits > 0) out += (out.empty() ? "" : " ") + std::to_string(x) + "," + std::to_string(y);
            }
        }
        return out;
    }
    return "";
}

// Whether the wolf, from its start, can come next to square TO through path squares, pits (jumped) and the
// barricades of GATES that MASK opens (each bit one of them).
bool WolfMazePuzzle::reachesNextTo(Point to, const std::vector<Point>& gates, uint32_t mask) const {
    if (!inside(start_.x, start_.y)) return false;
    std::vector<bool> seen(cells_.size(), false);
    std::vector<Point> open{start_};
    seen[size_t(start_.y * width_ + start_.x)] = true;
    while (!open.empty()) {
        const Point p = open.back();
        open.pop_back();
        for (int d = 0; d < 8; ++d) {
            const Point n = ahead(p, d);
            if (!inside(n.x, n.y)) continue;
            if (n.x == to.x && n.y == to.y) return true;
            if (seen[size_t(n.y * width_ + n.x)]) continue;
            const Kind k = at(n.x, n.y).kind;
            if (k == Empty || k == Switch || k == Exit) continue;
            if (k == HBarricade || k == VBarricade) {
                bool opened = at(n.x, n.y).barricade.label == kNoFlag;
                for (size_t g = 0; g < gates.size(); ++g) {
                    if ((mask & (1u << g)) && gates[g].x == n.x && gates[g].y == n.y) opened = true;
                }
                if (!opened) continue;
            }
            seen[size_t(n.y * width_ + n.x)] = true;
            open.push_back(n);
        }
    }
    return false;
}

// For the self-play aid: the name the commands are taken from, and the shortest list of the films given (each
// one of this maze's commands) that gets the wolf out, at most so many long, tried on copies of the maze as it
// stands now (switches pawed on the way counting for later steps); empty if there is none.
const std::string& WolfMazePuzzle::listName() const { return listName_; }

std::vector<std::string> WolfMazePuzzle::solveFilms(Engine& e, const std::vector<std::string>& films, size_t most) const {
    std::vector<std::pair<std::string, Command>> usable;
    for (const std::string& f : films) {
        const auto found = commandOf_.find(f);
        if (found != commandOf_.end() && found->second != None) usable.emplace_back(f, found->second);
    }
    if (usable.empty()) return {};
    // (A switch not yet pawed is gone for first, the wolf brought back after: game 16's maze is there for its
    // three switches, and getting out by its far end only brings the wolf home another way.)
    for (const bool toSwitch : {true, false}) {
        for (size_t length = 1; length <= most; ++length) {
            std::vector<size_t> pick(length, 0);
            for (;;) {
                std::vector<Command> commands;
                for (size_t i : pick) commands.push_back(usable[i].second);
                if (toSwitch ? pawsNewSwitch(e, commands) : getsOut(e, commands)) {
                    std::vector<std::string> out;
                    for (size_t i : pick) out.push_back(usable[i].first);
                    return out;
                }
                size_t k = length;
                while (k > 0 && ++pick[k - 1] == usable.size()) pick[--k] = 0;
                if (k == 0) break;
            }
        }
    }
    return {};
}

// Whether the commands, carried out on a copy, have the wolf paw a switch whose flag does not yet hold.
bool WolfMazePuzzle::pawsNewSwitch(Engine& e, const std::vector<Command>& commands) const {
    WolfMazePuzzle copy(*this);
    copy.simulating_ = true;
    copy.simFlags_.clear();
    const int32_t step = std::max(copy.stepTicks_, copy.backTicks_) + 1;
    for (Command c : commands) {
        if (!copy.command(e, c)) return false;
        for (int n = 0; n < 4000; ++n) {
            const Result r = copy.update(e, step);
            if (r == Blocked || r == Exited) return false;
            if (r != Running) break;
        }
    }
    for (const Cell& cell : cells_) {
        if (cell.kind != Switch || cell.lever.label == kNoFlag || e.flag(cell.lever.label, cell.lever.value)) continue;
        const auto set = copy.simFlags_.find(cell.lever.label);
        if (set != copy.simFlags_.end() && set->second == cell.lever.value) return true;
    }
    return false;
}

bool WolfMazePuzzle::getsOut(Engine& e, const std::vector<Command>& commands) const {
    WolfMazePuzzle copy(*this);
    copy.simulating_ = true;
    copy.simFlags_.clear();
    const int32_t step = std::max(copy.stepTicks_, copy.backTicks_) + 1;
    for (Command c : commands) {
        if (!copy.command(e, c)) return false;
        for (int n = 0; n < 4000; ++n) {
            const Result r = copy.update(e, step);
            if (r == Exited) return true;
            if (r == Blocked) return false;
            if (r != Running) break;
        }
    }
    return false;
}

void ShovelMeasurePuzzle::facts(std::vector<Fact>& out) const {
    // (The losing way out is labeled "failed", as the quiz's is: the other way the puzzle ends.)
    for (const SoundedOutcome* o : {&won_, &lost_}) {
        const char* label = o == &lost_ ? "failed" : "";
        if (o->change.scene != kNoScene) out.push_back({'s', o->change.scene, 1, label});
        if (o->flag.label != kNoFlag) out.push_back({'f', o->flag.label, o->flag.value, label});
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: the path walked to its end, the winning way out taken.
bool ShovelMeasurePuzzle::testSolve(Engine& e) {
    if (state != State::Run || ending_ || path_.empty()) return false;
    step_ = path_.size();
    at_ = target_ = path_.back().to;
    turning_ = moving_ = false;
    off_ = 0;
    end(e, won_);
    return true;
}

// For tests and the self-play aid: "next" is the next click along the path (the button that turns the shovel
// the way the path's step goes, or the go button); "exit", "exit:N" the ways out. The text "shovel" is its cell,
// its facing (NSEW), the path's step and the count off the path.
bool ShovelMeasurePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    const Rect* r = nullptr;
    if (name == "next" && step_ < path_.size() && idle()) {
        r = facing_ == path_[step_].facing ? &goPlace_ : &turnButtons_[size_t(buttonFor(path_[step_].facing))];
    } else {
        r = wayOutNamed(name, exits_);
    }
    return middlePoint(r, x, y);
}

std::string ShovelMeasurePuzzle::testText(const std::string& name) const {
    if (name != "shovel") return "";
    return std::to_string(at_.x) + "," + std::to_string(at_.y) + " " + std::string(1, "NESW"[facing_]) + " step " + std::to_string(step_) +
           " off " + std::to_string(off_);
}

int ShovelMeasurePuzzle::buttonFor(int facing) { return facing == kN ? 0 : facing == kS ? 1 : facing == kE ? 2 : 3; }

void BoxPushPuzzle::facts(std::vector<Fact>& out) const {
    for (const Goal& g : goals_) {
        outcomeFacts(out, g.outcome);
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: the first goal's piece put on its cell at rest, the puzzle ended by that goal's outcome.
bool BoxPushPuzzle::testSolve(Engine& e) {
    if (state != State::Run || ending_ || goals_.empty()) return false;
    const Goal& g = goals_[0];
    if (Piece* p = const_cast<Piece*>(find(g.piece))) {
        p->x = g.x, p->y = g.y;
        p->request = -1;
        p->doing = Doing::Nothing;
    }
    if (g.outcome.flag.label != kNoFlag) e.setFlag(g.outcome.flag);
    g.outcome.sound.play(e);
    ending_ = &g;
    handOverEnding(e, g.outcome.change, g.outcome.sound);
    return true;
}

// For tests and the self-play aid: "next" is the arrow of the next step of a shortest way to a goal, found by
// trying the moves, once the board is still; "exit", "exit:N" the ways out. The text "board" is where each piece
// is.
bool BoxPushPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    const Rect* r = nullptr;
    if (name == "next" && still() && !ending_) {
        const int d = nextStep();
        if (d >= 0) r = &arrows_[size_t(d)].place;
    } else {
        r = wayOutNamed(name, exits_);
    }
    return middlePoint(r, x, y);
}

std::string BoxPushPuzzle::testText(const std::string& name) const {
    if (name != "board") return "";
    std::string out;
    for (const Piece& p : pieces_) out += (out.empty() ? "" : " ") + p.name + "=" + std::to_string(p.x) + "," + std::to_string(p.y);
    return out;
}

bool BoxPushPuzzle::still() const {
    for (const Piece& p : pieces_) {
        if (p.kind != kLaser && (p.request >= 0 || !done(p))) return false;
    }
    return true;
}

// The self-play aid's search: over pushes alone, the player walking freely between them (through free cells,
// never a beam), each state known by the pieces' cells and the first cell the player can reach. The next step
// is the first of the walk to the next push, or that push. A way found is kept, state by state.
int BoxPushPuzzle::nextStep() const {
    int32_t width = 0;
    for (const std::string& row : rows_) width = std::max(width, int32_t(row.size()));
    const int32_t height = int32_t(rows_.size()), cells = width * height;
    if (cells <= 0) return -1;
    std::vector<int32_t> start;  // (the movable pieces' cells, the player's among them)
    std::vector<int> kinds;
    int player = -1;
    std::vector<std::pair<int32_t, int>> lasers;  // (cell, facing)
    int goalPiece = -1;
    int32_t goalCell = -1;
    for (const Piece& p : pieces_) {
        if (p.kind == kLaser) {
            lasers.push_back({p.y * width + p.x, p.facing});
            continue;
        }
        if (p.kind == kPlayer) player = int(start.size());
        for (const Goal& g : goals_) {
            if (g.piece == p.name) goalPiece = int(start.size()), goalCell = g.y * width + g.x;
        }
        start.push_back(p.y * width + p.x);
        kinds.push_back(p.kind);
    }
    if (player < 0 || goalPiece < 0) return -1;
    const auto walled = [&](int32_t x, int32_t y) { return wall(x, y); };
    // What blocks the player in a state: walls, pieces, lasers and their beams.
    const auto blocks = [&](const std::vector<int32_t>& pos, std::vector<char>& out) {
        out.assign(size_t(cells), 0);
        for (int32_t c = 0; c < cells; ++c) out[size_t(c)] = walled(c % width, c / width) ? 2 : 0;
        for (size_t i = 0; i < pos.size(); ++i) {
            if (int(i) != player) out[size_t(pos[i])] = 1;
        }
        for (const auto& [c, f] : lasers) out[size_t(c)] = 1;
        for (const auto& [c, f] : lasers) {
            int32_t x = c % width + kDx[f], y = c / width + kDy[f];
            while (!walled(x, y) && out[size_t(y * width + x)] != 1) {
                if (out[size_t(y * width + x)] == 0) out[size_t(y * width + x)] = 3;
                x += kDx[f], y += kDy[f];
            }
        }
    };
    // The cells the player can walk to, and for each the step it was come to by.
    const auto reach = [&](const std::vector<char>& block, int32_t from, std::vector<int>& came) {
        came.assign(size_t(cells), -2);
        std::vector<int32_t> queue{from};
        came[size_t(from)] = -1;
        for (size_t i = 0; i < queue.size(); ++i) {
            const int32_t c = queue[i];
            for (int d = 0; d < 4; ++d) {
                const int32_t x = c % width + kDx[d], y = c / width + kDy[d];
                if (x < 0 || y < 0 || x >= width || y >= height) continue;
                const int32_t n = y * width + x;
                if (block[size_t(n)] != 0 || came[size_t(n)] != -2) continue;
                came[size_t(n)] = d;
                queue.push_back(n);
            }
        }
    };
    const auto firstStep = [&](const std::vector<int>& came, int32_t from, int32_t to) {
        int step = -1;
        for (int32_t c = to; c != from && came[size_t(c)] >= 0;) {
            step = came[size_t(c)];
            c = (c / width - kDy[step]) * width + (c % width - kDx[step]);
        }
        return step;
    };
    struct Node {
        std::vector<int32_t> pos;
        int parent = -1, piece = -1, d = -1;
        int32_t from = -1;
    };
    const auto keyOf = [&](const std::vector<int32_t>& pos, const std::vector<int>& came) {
        std::string k;
        for (size_t i = 0; i < pos.size(); ++i) {
            if (int(i) != player) k += std::to_string(pos[i]) + ",";
        }
        int32_t least = pos[size_t(player)];
        for (int32_t c = 0; c < cells; ++c) {
            if (came[size_t(c)] != -2) {
                least = c;
                break;
            }
        }
        return k + "|" + std::to_string(least);
    };
    std::vector<char> block;
    std::vector<int> came;
    blocks(start, block);
    reach(block, start[size_t(player)], came);
    const std::string here = keyOf(start, came);
    // (The walk to a push's cell, then the push; or, with no push left, the walk to the goal.)
    const auto stepTo = [&](int32_t to, int d) {
        if (to == start[size_t(player)]) return d;
        return firstStep(came, start[size_t(player)], to);
    };
    const auto known = planned_.find(here);
    if (known != planned_.end()) return known->second.second < 0 ? stepTo(goalCell, -1) : stepTo(known->second.first, known->second.second);
    if (goalPiece == player && came[size_t(goalCell)] != -2) return stepTo(goalCell, -1);
    planned_.clear();
    // (Best first: the fewest cells of beam left, then the fewest pushes, as a breadth-first search over a board
    // of game 17's size runs out of room.)
    std::vector<Node> nodes{{start, -1, -1, -1, -1}};
    std::set<std::string> seen{here};
    std::priority_queue<std::pair<double, size_t>, std::vector<std::pair<double, size_t>>, std::greater<>> open;
    std::vector<int> depth{0};
    open.push({0, 0});
    while (!open.empty() && nodes.size() < 400000) {
        const size_t i = open.top().second;
        open.pop();
        const std::vector<int32_t> pos = nodes[i].pos;
        blocks(pos, block);
        reach(block, pos[size_t(player)], came);
        const bool done = goalPiece == player ? came[size_t(goalCell)] != -2 : pos[size_t(goalPiece)] == goalCell;
        if (done) {
            // Each state along the way, by its key, with the push made from it.
            for (size_t n = i; nodes[n].parent >= 0; n = size_t(nodes[n].parent)) {
                const Node& from = nodes[size_t(nodes[n].parent)];
                std::vector<char> fb;
                std::vector<int> fc;
                blocks(from.pos, fb);
                reach(fb, from.pos[size_t(player)], fc);
                planned_[keyOf(from.pos, fc)] = {nodes[n].from, nodes[n].d};
            }
            std::vector<char> eb;
            std::vector<int> ec;
            blocks(pos, eb);
            reach(eb, pos[size_t(player)], ec);
            planned_[keyOf(pos, ec)] = {goalCell, -1};
            blocks(start, block);
            reach(block, start[size_t(player)], came);
            const auto first = planned_.find(here);
            if (first == planned_.end()) return -1;
            return first->second.second < 0 ? stepTo(goalCell, -1) : stepTo(first->second.first, first->second.second);
        }
        for (size_t j = 0; j < pos.size(); ++j) {
            if (int(j) == player) continue;
            for (int d = 0; d < 4; ++d) {
                const int32_t px = pos[j] % width - kDx[d], py = pos[j] / width - kDy[d];
                if (px < 0 || py < 0 || px >= width || py >= height || came[size_t(py * width + px)] == -2) continue;
                std::vector<int32_t> next = pos;
                next[size_t(player)] = py * width + px;
                // The piece goes on while the cell ahead is free or a beam: a box one cell, a ball to its stop.
                bool moved = false;
                for (;;) {
                    const int32_t x = next[j] % width + kDx[d], y = next[j] / width + kDy[d];
                    if (walled(x, y)) break;
                    const int32_t c = y * width + x;
                    bool taken = false;
                    for (size_t k = 0; k < next.size(); ++k) taken = taken || (k != j && next[k] == c);
                    for (const auto& [lc, f] : lasers) taken = taken || lc == c;
                    if (taken) break;
                    next[j] = c;
                    moved = true;
                    if (kinds[j] == kBox) break;
                }
                if (!moved) continue;
                std::vector<char> nb;
                std::vector<int> nc;
                blocks(next, nb);
                reach(nb, next[size_t(player)], nc);
                if (!seen.insert(keyOf(next, nc)).second) continue;
                int beam = 0;
                for (char c : nb) beam += c == 3 ? 1 : 0;
                depth.push_back(depth[i] + 1);
                nodes.push_back({std::move(next), int(i), int(j), d, py * width + px});
                open.push({beam * 3 + depth.back() * 0.5, nodes.size() - 1});
            }
        }
    }
    return -1;
}

void GraphWalk::facts(std::vector<Fact>& out) const {
    for (uint16_t f : kindFlags_) {
        if (int16_t(f) != kNoFlag) out.push_back({'f', int16_t(f), 1, ""});
    }
}

void SentryPuzzle::facts(std::vector<Fact>& out) const {
    // (Each flag zone is a way the player may choose: the first with no condition of its own unlabeled, the one
    // the test hook walks into; the others apart, labeled.)
    bool first = true;
    for (size_t i = 0; i < zones_.size(); ++i) {
        const Zone& z = zones_[i];
        if (z.kind != Zone::kSetFlag || z.sets.label == kNoFlag) continue;
        const bool plain = first && z.when.label == kNoFlag;
        if (plain) first = false;
        out.push_back({'f', z.sets.label, z.sets.value, plain ? "" : "zone" + std::to_string(i)});
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: the robot put in the middle of the first flag zone with no condition of its own, as a player
// walking in would be (walls not asked: the zone's own test is the one that counts).
bool SentryPuzzle::testSolve(Engine& e) {
    (void)e;
    if (state != State::Run || caught_) return false;
    for (const Zone& z : zones_) {
        if (z.kind != Zone::kSetFlag || z.sets.label == kNoFlag || z.when.label != kNoFlag) continue;
        robot_.x = targetX_ = (z.area.left + z.area.right) / 2.0;
        robot_.y = targetY_ = (z.area.top + z.area.bottom) / 2.0;
        robot_.setSpeed(0);
        return true;
    }
    return false;
}

// For tests: "robot" is where the robot stands; the text "cell" its cell, "caught" 1 once caught.
bool SentryPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "robot") return false;
    x = int32_t(robot_.x);
    y = int32_t(robot_.y);
    return true;
}

std::string SentryPuzzle::testText(const std::string& name) const {
    if (name == "caught") return caught_ ? "1" : "0";
    if (name == "cell") return std::to_string(int32_t(robot_.x) / cell_) + "," + std::to_string(int32_t(robot_.y) / cell_);
    // ("grid": each row of cells, '.' where the robot can stand at the cell's middle, '#' where not; rows by '/'.)
    if (name == "grid") {
        std::string out;
        for (int32_t cy = 0; cy * cell_ < wall_.height; ++cy) {
            if (cy) out += "/";
            for (int32_t cx = 0; cx * cell_ < wall_.width; ++cx) out += canStand(cx * cell_ + cell_ / 2.0, cy * cell_ + cell_ / 2.0) ? '.' : '#';
        }
        return out;
    }
    // ("zones": each zone's kind, area, waiting time and the flag it sets; "guards": each sentry's place now and its
    // path's points.)
    if (name == "zones") {
        std::string out;
        for (const Zone& z : zones_) {
            out += (out.empty() ? "" : ";") + std::to_string(z.kind) + " " + std::to_string(z.area.left) + "," + std::to_string(z.area.top) + "," +
                   std::to_string(z.area.right) + "," + std::to_string(z.area.bottom) + " " + std::to_string(z.number) + " f" + std::to_string(z.sets.label) +
                   " w" + std::to_string(z.when.label);
        }
        return out;
    }
    // ("walls": the collision map's width and height, then each row's runs of wall pixels as start-end, rows by '/'.)
    if (name == "walls") {
        std::string out = std::to_string(wall_.width) + " " + std::to_string(wall_.height);
        for (int32_t y = 0; y < wall_.height; ++y) {
            out += "/";
            int32_t x = 0;
            bool first = true;
            while (x < wall_.width) {
                if (!wall_.wall(x, y)) {
                    ++x;
                    continue;
                }
                const int32_t from = x;
                while (x < wall_.width && wall_.wall(x, y)) ++x;
                out += (first ? "" : ",") + std::to_string(from) + "-" + std::to_string(x);
                first = false;
            }
        }
        return out;
    }
    // ("robot": its body's width and height, top speed and the cell's size.)
    if (name == "robot") {
        return std::to_string(robot_.width) + " " + std::to_string(robot_.height) + " " + std::to_string(topSpeed_) + " " + std::to_string(cell_) + " " +
               std::to_string(robot_.x) + " " + std::to_string(robot_.y) + " " + std::to_string(targetX_) + " " + std::to_string(targetY_) + " " +
               std::to_string(robot_.speed) + " " + std::to_string(robot_.heading) + " " + std::to_string(clock_.lastMs) + " " + std::to_string(caught_ ? 1 : 0);
    }
    if (name == "guards") {
        std::string out;
        for (const Guard& g : sentries_) {
            out += (out.empty() ? "" : ";") + std::to_string(int32_t(g.x)) + "," + std::to_string(int32_t(g.y)) + " m" + std::to_string(g.mode) + " v" +
                   std::to_string(int32_t(g.speed)) + " t" + std::to_string(g.turns) + " s" + std::to_string(g.steps) + " a" + std::to_string(g.sweep.at) + " r" + std::to_string(g.sweep.remainderMs) + " g" +
                   std::to_string(g.segment) + " q" + std::to_string(g.segmentMs) + " b" + std::to_string(g.started ? 1 : 0) + std::to_string(g.stopped ? 1 : 0) +
                   " x" + std::to_string(g.x) + "," + std::to_string(g.y) + " e" + std::to_string(g.endX) + "," + std::to_string(g.endY) + " c" +
                   std::to_string(g.caught ? 1 : 0) + " p";
            for (const auto& [px, py] : g.points) out += " " + std::to_string(int32_t(px)) + "," + std::to_string(int32_t(py));
        }
        return out;
    }
    return "";
}

}  // namespace
}  // namespace krol::game
