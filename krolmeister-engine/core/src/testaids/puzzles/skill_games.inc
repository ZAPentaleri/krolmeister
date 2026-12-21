// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/skill_games.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void PachinkoPuzzle::facts(std::vector<Fact>& out) const {
    exits_.facts(out);
    const Outcome& won = climbers_[0].result;
    outcomeFacts(out, won);
}

bool PachinkoPuzzle::testSolve(Engine& e) { return solveFlagThenScene(e, climbers_[0].result); }

// For tests: "next" is the launcher (a game of chance: balls are sent until a climber reaches the top).
bool PachinkoPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const Rect* r = nullptr;
    if (name == "exit" && !exits_.empty()) r = &exits_[0].area;
    else if (name == "next" && state == State::Run && stage_ == Stage::Running) r = &launcher_;
    return middlePoint(r, x, y);
}

bool PachinkoPuzzle::same(const Rect& a, const Rect& b) { return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom; }

// For tests: "aim" (and "next"), the middle of the place the clip playing aims at (where to hold the pointer to
// block it).
bool BlockingPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if ((name != "aim" && name != "next") || move_ < 0) return false;
    const Place* p = placeOf(moves_[size_t(move_)].place);
    if (!p) return false;
    middlePoint(p->area, x, y);
    return true;
}

void FishingPuzzle::facts(std::vector<Fact>& out) const {
    const auto add = [&](const SoundedEnding& o, const std::string& why) {
        outcomeFacts(out, o, why);
    };
    for (const Kind& k : kinds_) add(k.outcome, "catch:" + k.name);
    add(line_.out, "exit");
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

bool FishingPuzzle::testSolve(Engine& e) {
    if (state != State::Run || kinds_.empty()) return false;
    end(e, kinds_[0].outcome);
    return true;
}

// For tests: "catch:NAME" is a point to aim the hook at so that the first catch is a NAME (worked out by running
// the fish already swimming and the hook ahead), if one can be had now; "exit" draws the line out.
bool FishingPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    if (name == "exit") {
        x = (line_.channel.left + line_.channel.right) / 2;
        y = line_.outY / 2;
        return true;
    }
    // ("for:SCENE" and "forflag:FLAG", for the self-play aid: the catch that leads there, if it can be had now;
    // else the hook is kept where it is, to wait for one.)
    int want = 0;
    const bool byScene = numberAfter(name, "for:", want), byFlag = !byScene && numberAfter(name, "forflag:", want);
    if (byScene || byFlag) {
        for (const Kind& k : kinds_) {
            if (byScene ? int(k.outcome.change.scene) != want : k.outcome.flag.label != want) continue;
            if (testPoint("catch:" + k.name, x, y)) return true;
            x = int32_t(hook_.x);
            y = int32_t(hook_.y);
            return true;
        }
        return false;
    }
    if (name.rfind("catch:", 0) != 0) return false;
    const std::string wanted = name.substr(6);
    int bestTicks = INT32_MAX;
    const int32_t cx = (line_.channel.left + line_.channel.right) / 2;
    for (int32_t aim = line_.channel.top; aim < line_.channel.bottom; aim += 3) {
        Hook h = hook_;
        aimAt(h, cx, aim);
        std::vector<Swimmer> fish = fish_;
        for (int t = 1; t < 400 && t < bestTicks; ++t) {
            moveHook(h, 1);
            bool gone = false;
            for (Swimmer& f : fish) {
                if (f.done) continue;
                f.done = swim(f, 1);
            }
            const int caught = caughtBy(h, fish);
            if (caught >= 0) {
                if (kinds_[size_t(fish[size_t(caught)].kind)].name == wanted) {
                    bestTicks = t;
                    x = cx;
                    y = aim;
                }
                gone = true;
            }
            if (gone) break;
        }
    }
    return bestTicks != INT32_MAX;
}

// For tests: "fish", where the hook and each fish are.
std::string FishingPuzzle::testText(const std::string& name) const {
    if (name != "fish") return "";
    std::string out = "hook " + std::to_string(int(hook_.x)) + "," + std::to_string(int(hook_.y)) + (linePicture_ ? "" : " (no picture)");
    for (const Swimmer& f : fish_) {
        out += "; " + kinds_[size_t(f.kind)].name + " " + std::to_string(int(f.x)) + "," + std::to_string(int(f.y)) + (f.leftward ? " <" : " >");
    }
    return out;
}

void CookingPuzzle::facts(std::vector<Fact>& out) const {
    const auto add = [&](const SoundedEnding& o, const char* why) {
        outcomeFacts(out, o, why);
    };
    add(served_, "");
    add(fire_, "failed");
    for (const Plate& p : platesRead_) {
        flagFact(out, p.flag);
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

bool CookingPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    end(e, served_);
    return true;
}

// For tests: "next" is the next click on the way to serving the plates (see `nextClick`); "state" says what is
// where.
bool CookingPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "next") return false;
    Rect r;
    if (!nextClick(r)) return false;
    middlePoint(r, x, y);
    return true;
}

std::string CookingPuzzle::testText(const std::string& name) const {
    if (name != "state") return "";
    std::string out = "held " + (held_ ? foods_[size_t(held_->food)].name + (held_->bin ? " (bin)" : "") : std::string("-"));
    for (size_t i = 0; i < processors_.size(); ++i) {
        for (const auto& s : slots_[i]) out += "; " + (s ? foods_[size_t(s->food)].name + "/" + std::to_string(s->state) : std::string("-"));
    }
    out += "; plates " + std::to_string(plates_.size());
    return out;
}

// For tests: one plate at a time, the next click toward serving it. Each ordered food still missing is a want, made
// along a chain of processors from a bin's food (a raw food made into another, and that into the next); its needed
// toppings go on at the first processor of the chain that takes them. In hand: a finished want goes onto the plate's
// tab, a needed topping onto a food that takes it, a food of a chain onto the next processor, a bin's food back to
// its bin, anything else into the trash. Empty-handed: a food cooked on a cooking processor is taken up before it
// burns; a food short of a topping it can take here has it fetched; a food that is finished, or to go on along its
// chain, is taken up; else a want nothing is under way for is started from its bin; and a plate with everything on it
// is opened and served.
bool CookingPuzzle::nextClick(Rect& r) const {
    if (bookOpen_) {
        r = closeBookArea_;
        return true;
    }
    if (plates_.empty()) return false;
    const Plate& p = plates_[0];
    struct Want {
        std::string food;
        std::map<std::string, int> toppings;
    };
    std::vector<Want> wants;
    for (const Line& l : p.order) {
        const int missing = l.picked - countOf(p.on, l.food);
        for (int i = 0; i < missing; ++i) {
            Want w{l.food, {}};
            for (const Line& c : l.needs) {
                if (c.picked > 0) w.toppings[c.food] = c.picked;
            }
            wants.push_back(w);
        }
    }
    if (open_ >= 0) {
        r = wants.empty() && open_ == 0 ? serveArea_ : closeArea_;
        return true;
    }
    if (wants.empty()) {
        r = p.tab;
        return true;
    }
    const auto nameOf = [&](const Item& it) -> const std::string& { return foods_[size_t(it.food)].name; };
    const auto toppingCount = [&](const Item& it, const std::string& t) {
        int n = 0;
        for (const ItemRef& x : it.toppings) n += nameOf(*x) == t ? 1 : 0;
        return n;
    };
    const auto finished = [&](const Item& it, const Want& w) {
        if (nameOf(it) != w.food || it.state != 1) return false;
        for (const auto& t : w.toppings) {
            if (toppingCount(it, t.first) != t.second) return false;
        }
        return true;
    };
    // The processor that makes a food, and the making.
    const auto maker = [&](const std::string& food, const Making*& making) -> int {
        for (size_t i = 0; i < processors_.size(); ++i) {
            for (const Making& m : processors_[i].makes) {
                if (m.to == food) {
                    making = &m;
                    return int(i);
                }
            }
        }
        return -1;
    };
    // A want's chain: the foods it is made from, last first (the want, the food it is made of, ...).
    const auto chainOf = [&](const std::string& want) {
        std::vector<std::string> chain{want};
        const Making* m = nullptr;
        while (maker(chain.back(), m) >= 0 && chain.size() < 8) chain.push_back(m->from);
        return chain;
    };
    const auto onChain = [&](const std::string& food, const Want& w) {
        const std::vector<std::string> c = chainOf(w.food);
        return std::find(c.begin(), c.end(), food) != c.end();
    };
    const auto freePlace = [&](int proc) -> int {
        for (size_t k = 0; k < slots_[size_t(proc)].size(); ++k) {
            if (!slots_[size_t(proc)][k]) return int(k);
        }
        return -1;
    };
    // The making at a place (what its food was made of there).
    const auto makingAt = [&](size_t i, size_t k) -> const Making* {
        for (const Making& m : processors_[i].makes) {
            if (m.from == slotFrom_[i][k]) return &m;
        }
        return nullptr;
    };
    // A topping a food at a place needs for a want and can take there.
    const auto toppingWanted = [&](size_t i, size_t k, const Want& w, std::string& topping) {
        const ItemRef& s = slots_[i][k];
        const Making* m = makingAt(i, k);
        if (!s || !m || !onChain(nameOf(*s), w)) return false;
        for (const auto& t : w.toppings) {
            if (std::find(m->toppings.begin(), m->toppings.end(), t.first) == m->toppings.end()) continue;
            if (toppingCount(*s, t.first) < t.second) {
                topping = t.first;
                return true;
            }
        }
        return false;
    };
    // Which wants have a food under way (on a processor or in hand), each counted once.
    std::vector<bool> underWay(wants.size(), false);
    std::vector<const Item*> inPlay;
    for (size_t i = 0; i < processors_.size(); ++i) {
        for (const ItemRef& s : slots_[i]) {
            if (s) inPlay.push_back(s.get());
        }
    }
    if (held_ && !held_->bin) inPlay.push_back(held_.get());
    for (const Item* it : inPlay) {
        for (size_t w = 0; w < wants.size(); ++w) {
            if (!underWay[w] && onChain(nameOf(*it), wants[w])) {
                underWay[w] = true;
                break;
            }
        }
    }
    if (held_) {
        const std::string& name = nameOf(*held_);
        if (!held_->bin) {
            for (const Want& w : wants) {
                if (finished(*held_, w)) {
                    r = p.tab;
                    return true;
                }
            }
        }
        // A needed topping onto a food that takes it.
        for (size_t i = 0; i < processors_.size(); ++i) {
            for (size_t k = 0; k < slots_[i].size(); ++k) {
                for (const Want& w : wants) {
                    std::string t;
                    if (toppingWanted(i, k, w, t) && t == name) {
                        r = processors_[i].places[k].top;
                        return true;
                    }
                }
            }
        }
        // A food of a chain onto the next processor (a bin's food only for a want with nothing under way).
        for (size_t wi = 0; wi < wants.size(); ++wi) {
            if (held_->bin && underWay[wi]) continue;
            const std::vector<std::string> chain = chainOf(wants[wi].food);
            for (size_t c = 1; c < chain.size(); ++c) {
                if (chain[c] != name) continue;
                const Making* m = nullptr;
                const int proc = maker(chain[c - 1], m);
                const int k = proc >= 0 ? freePlace(proc) : -1;
                if (k >= 0) {
                    r = processors_[size_t(proc)].places[size_t(k)].drop;
                    return true;
                }
            }
        }
        r = held_->bin ? foods_[size_t(held_->food)].bin : trash_;
        return true;
    }
    // Empty-handed: cooked food is taken up before it burns.
    for (size_t i = 0; i < processors_.size(); ++i) {
        if (!processors_[i].cooks) continue;
        for (size_t k = 0; k < slots_[i].size(); ++k) {
            if (slots_[i][k] && slots_[i][k]->state >= 1) {
                r = processors_[i].places[k].take;
                return true;
            }
        }
    }
    for (size_t i = 0; i < processors_.size(); ++i) {
        for (size_t k = 0; k < slots_[i].size(); ++k) {
            const ItemRef& s = slots_[i][k];
            if (!s) continue;
            for (const Want& w : wants) {
                std::string t;
                if (toppingWanted(i, k, w, t)) {
                    const int f = foodNamed(t);
                    if (f >= 0 && !foods_[size_t(f)].bin.empty()) {
                        r = foods_[size_t(f)].bin;
                        return true;
                    }
                }
            }
            if (processors_[i].cooks) continue;  // (still cooking: left to cook)
            for (const Want& w : wants) {
                if (finished(*s, w) || (onChain(nameOf(*s), w) && nameOf(*s) != w.food)) {
                    r = processors_[i].places[k].take;
                    return true;
                }
            }
        }
    }
    for (size_t wi = 0; wi < wants.size(); ++wi) {
        if (underWay[wi]) continue;
        const std::vector<std::string> chain = chainOf(wants[wi].food);
        const int f = foodNamed(chain.back());
        if (f >= 0 && !foods_[size_t(f)].bin.empty()) {
            r = foods_[size_t(f)].bin;
            return true;
        }
    }
    return false;
}

void WhackItPuzzle::facts(std::vector<Fact>& out) const {
    if (flag_ != 0xFFFF) out.push_back({'f', int16_t(flag_), 1, ""});
    sceneFact(out, lost_.change, "failed");
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: every bee flying downed at once and kept down for a minute, as a quick hand would (the scene then
// answers the flag of no bee flying).
bool WhackItPuzzle::testSolve(Engine& e) {
    if (state != State::Run || !active_ || ending_) return false;  // (not once the loss is under way)
    for (Bee& b : bees_) {
        if (b.state < kCalm) continue;
        b.film = 2;
        b.frame = 0;
        b.speed = 0;
        b.angle = 3.141592653589793 / 2;
        b.pushX = 0, b.pushY = 5;
        b.state = kStunned;
        b.timer = e.totalTimeMs() + 60000;
    }
    return true;
}

// For tests and the self-play aid: "next" is a flying bee (an angry one first), where it will be a moment on.
// The text "bees" counts the bees down and flying, and the stings.
bool WhackItPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "next" || !active_) return false;
    const Bee* best = nullptr;
    for (const Bee& b : bees_) {
        if (b.state < kCalm) continue;
        if (!best || (b.state == kAngry && best->state != kAngry)) best = &b;
    }
    if (!best) return false;
    const double lead = 0.1;
    x = int32_t(best->x + best->speed * std::cos(best->angle) * lead);
    y = int32_t(best->y - best->speed * std::sin(best->angle) * lead);
    return true;
}

std::string WhackItPuzzle::testText(const std::string& name) const {
    if (name != "bees") return "";
    size_t down = 0;
    for (const Bee& b : bees_) down += b.state < kCalm ? 1 : 0;
    return std::to_string(down) + " of " + std::to_string(bees_.size()) + " down, " + std::to_string(stings_) + " stings";
}

void SkeeBallPuzzle::facts(std::vector<Fact>& out) const {
    for (const auto& [name, o] : outcomes_) {
        outcomeFacts(out, o);
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
}

// For tests: every outcome not yet given this visit given, those without a scene first and then the first with
// one, which ends the puzzle, as a player could give them all in one visit.
bool SkeeBallPuzzle::testSolve(Engine& e) {
    if (state != State::Run || ending_) return false;
    const SoundedOutcome* last = nullptr;
    bool gave = false;
    for (const auto& [name, o] : outcomes_) {
        if (given_.count(name) != 0) continue;
        if (o.change.scene != kNoScene) {
            if (!last) last = &o, given_.insert(name);
            continue;
        }
        given_.insert(name);
        gave = true;
        if (o.flag.label != kNoFlag) e.setFlag(o.flag);
        o.sound.play(e);
    }
    if (!last) return gave;
    rolling_.clear();
    holding_ = aiming_ = false;
    if (last->flag.label != kNoFlag) e.setFlag(last->flag);
    last->sound.play(e);
    ending_ = last;
    handOverEnding(e, last->change, last->sound);  // (asked for at once, as the original does: see update)
    return true;
}

// For tests and the self-play aid: "button" gives a ball; "ball" is where to press on it, and "pull" where to
// let go: a shot, found by trying shots as the puzzle would roll them, that comes down on a flipper not yet
// showing the state of the outcome with a scene. The text "flippers" is each flipper's state.
bool SkeeBallPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    Rect r;
    if (name == "button" && !holding_ && !aiming_ && filmDone()) r = button_;
    else if (name == "ball" && holding_) r = grab_;
    else if (name == "pull" && (holding_ || aiming_)) return pullPoint(x, y);
    else if (name == "exit" && !exits_.empty()) r = exits_[0].area;
    if (r.empty()) return false;
    middlePoint(r, x, y);
    return true;
}

std::string SkeeBallPuzzle::testText(const std::string& name) const {
    if (name != "flippers") return "";
    std::string out;
    for (const Flipper& f : flippers_) out += (out.empty() ? "" : " ") + f.state + (f.spinning ? "*" : "");
    return out;
}

// The self-play aid's shot: pulls tried over the record's angles and speeds, each rolled as the puzzle would,
// the first to come down on a wanted flipper (its middle nearest) kept.
bool SkeeBallPuzzle::pullPoint(int32_t& x, int32_t& y) const {
    std::string goal;
    for (const auto& [name, o] : outcomes_) {
        if (o.change.scene != kNoScene) goal = name;
    }
    if (goal.empty()) return false;
    std::set<int> wanted;
    for (size_t i = 0; i < flippers_.size(); ++i) {
        if (flippers_[i].state != goal && !flippers_[i].spinning) wanted.insert(int(i));
    }
    if (wanted.empty()) return false;
    const int32_t cx = grab_.left + grab_.width() / 2, cy = grab_.top + grab_.height() / 2;
    double best = 1e18;
    bool found = false;
    for (int32_t dy = -60; dy <= 60; dy += 2) {
        for (int32_t dx = 1; dx <= 60; dx += 2) {
            double angle = 0, speed = 0;
            aimAt(cx + dx, cy + dy, angle, speed);
            Ball b = newBall();
            b.thing.walls = {&laneWall_};
            b.thing.setHeading(angle);
            b.thing.speed = speed;
            int hit = -1;
            for (int t = 1; t < 5000 && hit == -1; ++t) hit = roll(b, t / 50.0);
            if (hit < 0 || wanted.count(hit) == 0) continue;
            const Rect& r = flippers_[size_t(hit)].place;
            const double d = std::hypot((r.left + r.right) / 2.0 - b.thing.x, (r.top + r.bottom) / 2.0 - b.thing.y);
            if (d < best) best = d, x = cx + dx, y = cy + dy, found = true;
        }
    }
    return found;
}

void DancePuzzle::facts(std::vector<Fact>& out) const {
    for (const Step& s : steps_) {
        if (s.flag != 0xFFFF) out.push_back({'f', int16_t(s.flag), 1, ""});
    }
}

// For tests and the self-play aid: "next" is the button of the move the step now on wants (none between steps).
bool DancePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "next" || current_ < 0) return false;
    for (const Move& m : moves_) {
        if (m.film != steps_[size_t(current_)].film) continue;
        middlePoint(m.place, x, y);
        return true;
    }
    return false;
}

void StakeOutPuzzle::facts(std::vector<Fact>& out) const { (void)out; }

// For tests and the self-play aid: "next" is the marked person's shadow while it can be clicked.
bool StakeOutPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || name != "next" || !clicksAllowed_) return false;
    for (size_t i = 0; i < people_.size(); ++i) {
        const Person& p = people_[i];
        if (!p.marked || !hittable(p)) continue;
        const Rect& r = spots_[size_t(p.spot)].place;
        middlePoint(r, x, y);
        return true;
    }
    return false;
}

void ArcadePuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
}

bool ArcadePuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "steer", the key a player would hold now: "serve" with the ball on the paddle; else "left", "right" or
// "stay", toward where the ball will come down to the paddle's line (off the side walls, bricks not foreseen), met
// at a point of the paddle that moves with the bricks left, so the ball does not keep one path; "wait" between
// sublevels.
std::string ArcadePuzzle::testText(const std::string& name) const {
    if (name != "steer" || state != State::Run) return "";
    if (stage_ != Stage::Play) return "wait";
    if (onPaddle_) return "serve";
    const double wl = window_.left, wr = double(window_.right - ballW());
    double x = ballX_;
    if (dy_ > 0.0001) {
        const double travel = (double(paddleTop() - ballH()) - ballY_) / dy_;
        x = ballX_ + dx_ * std::max(travel, 0.0);
        const double span = std::max(wr - wl, 1.0);
        double from = std::fmod(x - wl, 2 * span);
        if (from < 0) from += 2 * span;
        x = wl + (from <= span ? from : 2 * span - from);
    }
    const int left = int(std::count_if(bricks_.begin(), bricks_.end(), [](const Brick& b) { return b.kind >= 0; }));
    const double offset = double((left % 5) - 2) * double(paddleW()) / 7.0;
    const double want = x + double(ballW()) / 2 - double(paddleW()) / 2 + offset;
    if (paddleX_ > want + 2) return "left";
    if (paddleX_ < want - 2) return "right";
    return "stay";
}

void WhalePuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
    exitFacts(out, exit_);
}

// For tests: "start", the start (or try-again) button while it takes a press; "quit", the quit button.
bool WhalePuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run) return false;
    const size_t b = name == "start" ? 0 : name == "quit" ? 1 : 2;
    if (b > 1 || mark_[b] != 0) return false;
    if (b == 0 && stage_ != Stage::Start && stage_ != Stage::TryAgain) return false;
    return middlePoint(buttonPlace_[b], x, y);
}

// For tests: "steer", the key a player would hold now, as "key:N" with the record's own key number ("none": no key),
// while play runs: up to the surface when the air runs low or a hazard comes at her depth, else to the depth of the
// next fish coming that no hazard guards, waiting for it a quarter of the way across.
std::string WhalePuzzle::testText(const std::string& name) const {
    if (name != "steer" || state != State::Run || stage_ != Stage::Play) return "";
    if (whale_ != Whale::Swim) return "none";
    const auto key = [&](int i) { return "key:" + std::to_string(keys_[size_t(i)]); };
    const float l = whaleX_, t = whaleTop_;
    const float w = float(whaleW()), h = float(whaleH());
    if (under_ && level_ >= 5) return key(2);
    const auto height = [&](const Thing& th) { return float(kinds_[th.hazard ? 1 : 0][size_t(th.kind)].source.height()); };
    const auto width = [&](const Thing& th) { return float(kinds_[th.hazard ? 1 : 0][size_t(th.kind)].source.width()); };
    // (A hazard ahead within reach, at a depth that meets hers.)
    const auto guarded = [&](float top, float reach) {
        for (const Thing& th : things_) {
            if (!th.hazard || th.x + width(th) < l - 4 || th.x > l + w + reach) continue;
            if (float(th.y) <= top + h + 6 && float(th.y) + height(th) >= top - 6) return true;
        }
        return false;
    };
    if (guarded(t, 140)) return t > float(surfaceLine_) ? key(2) : key(0);
    const Thing* best = nullptr;
    for (const Thing& th : things_) {
        if (th.hazard || th.x + width(th) < l) continue;
        const float want = std::clamp(float(th.y) + height(th) / 2 - h / 2, float(surfaceLine_), float(bottomLine_) - h + 1);
        if (guarded(want, th.x - l + width(th))) continue;
        if (!best || th.x < best->x) best = &th;
    }
    if (best) {
        const float want = std::clamp(float(best->y) + height(*best) / 2 - h / 2, float(surfaceLine_), float(bottomLine_) - h + 1);
        if (t < want - 3) return key(3);
        if (t > want + 6) return key(2);
    }
    const float home = float(play_.left) + float(play_.width()) / 4;
    if (l < home - 8) return key(1);
    if (l > home + 8) return key(0);
    return "none";
}

void TossPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    sceneFact(out, throw_);
    // (What a throw may set: how it went, and for basketball the positions and the win.)
    for (int16_t f : flags_) {
        if (f != kNoFlag) out.push_back({'f', f, 1, ""});
    }
    if (bball_) {
        for (int16_t f : positionFlags_) {
            if (f != kNoFlag) out.push_back({'f', f, 1, ""});
        }
        if (winFlag_ != kNoFlag) out.push_back({'f', winFlag_, 1, ""});
    }
}

// For tests: "next", the part to press toward the right throw for the position: the right angle, then the power
// stepped (or chosen) toward the right one, then the shoot button.
bool TossPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || pressed_ >= 0 || name != "next") return false;
    const auto& want = correct_[bball_ ? size_t(std::clamp(position_, 0, 3)) : 0];
    const Rect* r = nullptr;
    if (bball_) {
        if (angle_ != want.second && want.second < angleSpot_.size()) r = &angleSpot_[want.second];
        else if (power_ < want.first) r = &buttonSpot_[kPlus];
        else if (power_ > want.first) r = &buttonSpot_[kMinus];
        else r = &buttonSpot_[kShoot];
    } else {
        if (power_ != want.first && want.first < powerSpot_.size()) r = &powerSpot_[want.first];
        else if (angle_ < want.second) r = &buttonSpot_[kPlus];
        else if (angle_ > want.second) r = &buttonSpot_[kMinus];
        else r = &buttonSpot_[kShoot];
    }
    return middlePoint(r, x, y);
}

}  // namespace
}  // namespace krol::game
