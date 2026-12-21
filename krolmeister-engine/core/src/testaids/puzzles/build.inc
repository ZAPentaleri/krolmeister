// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/build.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void OneBuildPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool OneBuildPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// "pieceN": a place to click where loose piece N (from 1) is the one picked up.
// "homeN": where to click, holding piece N unturned, to put it in its place.
// "exit": the way out.
bool OneBuildPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    // ("check": the area whose click has the pieces judged, where the record has one.)
    if (name == "check") {
        middlePoint(checkSpot_, x, y);
        return !checkSpot_.empty();
    }
    int asked = 0;
    const bool home = numberAfter(name, "home", asked);
    if (!home && !numberAfter(name, "piece", asked)) return false;
    const int n = asked - 1;
    if (n < 0 || size_t(n) >= pieces_.size()) return false;
    const Piece& p = pieces_[size_t(n)];
    if (home) {
        x = p.home.left + p.faces[0]->width / 2;
        y = p.home.top + p.faces[0]->height / 2;
        return true;
    }
    for (y = p.at.top + 2; y < p.at.bottom; y += 4) {
        for (x = p.at.left + 2; x < p.at.right; x += 4) {
            if (!exitSpot_.contains(x, y) && topLooseAt(x, y) == n) return true;
        }
    }
    return false;
}

// "turnsN": how many quarter turns piece N (from 1) needs to be the right way up.
std::string OneBuildPuzzle::testText(const std::string& name) const {
    int asked = 0;
    if (!numberAfter(name, "turns", asked)) return "";
    const int n = asked - 1;
    if (n < 0 || size_t(n) >= pieces_.size()) return "";
    return std::to_string((4 - pieces_[size_t(n)].turn) % 4);
}

void MultiBuildPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool MultiBuildPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

// "kindN": a place to click where a loose thing of kind N (from 1) is the one picked.
// "held": the middle of the thing in hand (or of its close-up). "target": the middle of
// the area. "finish", "finish2": the areas that end the puzzle.
bool MultiBuildPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    auto middle = [&](const Rect& r) { return middlePoint(r, x, y); };
    if (name == "target") return middle(target_);
    // ("exit": the way the record's exit outcome is taken, a finish area, the second where there is one. "next", where
    // nothing need be put in: that finish area, which judges it done.)
    if (name == "exit" || (name == "next" && needed_ == 0 && held_ < 0)) return middle(finishSpot_[1].empty() ? finishSpot_[0] : finishSpot_[1]);
    if (name == "finish") return middle(finishSpot_[0]);
    if (name == "finish2") return middle(finishSpot_[1]);
    if (name == "held") return held_ >= 0 && middle(things_[size_t(held_)].at);
    int asked = 0;
    if (!numberAfter(name, "kind", asked)) return false;
    const int k = asked - 1;
    if (k < 0 || size_t(k) >= kinds_.size()) return false;
    for (const Thing& t : things_) {
        if (t.kind != k) continue;
        for (y = t.at.top + 2; y < t.at.bottom; y += 4) {
            for (x = t.at.left + 2; x < t.at.right; x += 4) {
                const int top = topLooseAt(x, y);
                if (top >= 0 && things_[size_t(top)].kind == k) return true;
            }
        }
    }
    return false;
}

void OneBuildWithCounter::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool OneBuildWithCounter::testSolve(Engine& e) { return solveWith(e, solved_); }

// For tests: "next" is the click that works toward every piece in its place (a piece taken up, or the
// piece in hand put in its place); "turn" is a piece that is not turned as wanted, for a click of the right
// button, or a spot over nothing if every piece is; "wrong" is, for the piece in hand, a place not its own.
bool OneBuildWithCounter::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    if (state != State::Run || stage_ != Stage::Playing) return false;
    // ("unturned": a piece that is not turned as wanted, and nothing if every piece is.)
    if (name == "unturned") {
        if (held_ >= 0) return false;
        for (const Piece& q : pieces_) {
            const Kind& k = kinds_[q.kind];
            if (q.gone || q.right || !turns_ || q.turn == (k.wantedTurn & 3)) continue;
            return visiblePoint(q, x, y);
        }
        return false;
    }
    // ("turn": with a piece in hand not yet turned as wanted, anywhere; else a piece not placed and not turned as
    // wanted, which the right button turns and takes up; nothing when every piece is turned.)
    if (name == "turn") {
        if (!turns_) return false;
        if (held_ >= 0) {
            const Piece& q = pieces_[size_t(held_)];
            if (q.turn == (kinds_[q.kind].wantedTurn & 3)) return false;
            x = q.x + grabX_;
            y = q.y + grabY_;
            return true;
        }
        for (const Piece& q : pieces_) {
            const Kind& k = kinds_[q.kind];
            if (q.gone || q.right || q.turn == (k.wantedTurn & 3)) continue;
            if (visiblePoint(q, x, y)) return true;
        }
        return false;
    }
    // (While a close-up shows, "next" is a point of the piece taken up with it; a click anywhere takes the close-up
    // down.)
    if (closeUp_ >= 0 && name == "next") return visiblePoint(pieces_[size_t(closeUp_)], x, y);
    if (held_ >= 0) {
        const Piece& q = pieces_[size_t(held_)];
        size_t kind = q.kind;
        if (name == "wrong") kind = (kind + 1) % kinds_.size();
        else if (name != "next") return false;
        else if (turns_ && q.turn != (kinds_[q.kind].wantedTurn & 3)) return false;  // (turned first)
        const Rect& slot = kinds_[kind].slot;
        const Rect me = outline(q);
        // (Where the drop mode leaves a piece where it is let go, a place still holding another piece not yet
        // placed is not covered over: the piece in hand is set aside, off every place, as a player would.)
        if (name == "next" && dropMode_ == 2) {
            for (size_t i = 0; i < pieces_.size(); ++i) {
                const Piece& o = pieces_[i];
                if (int(i) == held_ || o.gone || o.right || !within(outline(o), slot)) continue;
                return asidePoint(me, x, y);
            }
        }
        // (In the middle of the place, so that a small piece lies well inside a large region.)
        x = slot.left + (slot.width() - me.width()) / 2 + grabX_;
        y = slot.top + (slot.height() - me.height()) / 2 + grabY_;
        return true;
    }
    if (name != "next") return false;
    // (First a piece whose own place holds no other piece still to place, then any.)
    const auto placeClear = [&](const Piece& q) {
        for (const Piece& o : pieces_) {
            if (&o != &q && !o.gone && !o.right && within(outline(o), kinds_[q.kind].slot)) return false;
        }
        return true;
    };
    for (int pass = 0; pass < 2; ++pass) {
        for (const Piece& q : pieces_) {
            if (q.gone || q.right || (pass == 0 && !placeClear(q))) continue;
            if (visiblePoint(q, x, y)) return true;
        }
    }
    // (Every piece still to place is covered: the middle of one, where a click takes up the piece over it.)
    for (const Piece& q : pieces_) {
        if (q.gone || q.right) continue;
        const Rect r = outline(q);
        middlePoint(r, x, y);
        return pieceAt(x, y) >= 0;
    }
    return false;
}

std::string OneBuildWithCounter::testText(const std::string& name) const {
    if (name == "pieces") {  // (each piece: kind@place, turn, R right, v reachable by a click; then the held one)
        std::string out;
        for (const Piece& q : pieces_) {
            int32_t x = 0, y = 0;
            out += std::to_string(q.kind) + "@" + std::to_string(q.x) + "," + std::to_string(q.y) + "t" + std::to_string(q.turn) +
                   (q.right ? "R" : "") + (visiblePoint(q, x, y) ? "v" : "") + " ";
        }
        out += "held " + std::to_string(held_) + " places";
        for (const Kind& k : kinds_) out += " " + std::to_string(k.slot.left) + "," + std::to_string(k.slot.top) + "w" + std::to_string(k.wantedTurn);
        return out;
    }
    return name == "right" ? std::to_string(right_) : name == "wrong" ? std::to_string(wrong_) : "";
}

// For tests: a point at which the piece in hand, held as it is, lies clear of every place and every other piece.
bool OneBuildWithCounter::asidePoint(const Rect& me, int32_t& x, int32_t& y) const {
    const auto clear = [&](const Rect& a, const Rect& b) {
        return a.right <= b.left - tolerance_ || a.left >= b.right + tolerance_ || a.bottom <= b.top - tolerance_ ||
               a.top >= b.bottom + tolerance_;
    };
    for (int32_t top = 0; top + me.height() < 400; top += 6) {
        for (int32_t left = 0; left + me.width() < 620; left += 6) {
            const Rect r{left, top, left + me.width(), top + me.height()};
            bool ok = clear(r, exitSpot_);
            for (const Kind& k : kinds_) ok = ok && clear(r, k.slot);
            for (size_t i = 0; ok && i < pieces_.size(); ++i) ok = int(i) == held_ || pieces_[i].gone || clear(r, outline(pieces_[i]));
            if (!ok) continue;
            x = left + grabX_;
            y = top + grabY_;
            return true;
        }
    }
    return false;
}

// A point of a piece where it is the one a click would take up.
bool OneBuildWithCounter::visiblePoint(const Piece& q, int32_t& x, int32_t& y) const {
    const Rect me = outline(q);
    const int mine = int(&q - pieces_.data());
    for (int32_t dy = me.height() / 2; dy < me.height(); dy += 2) {
        for (int32_t dx = me.width() / 2; dx < me.width(); dx += 2) {
            for (int sx : {1, -1}) {
                x = me.left + (sx > 0 ? dx : me.width() - 1 - dx);
                y = me.top + (sx > 0 ? dy : me.height() - 1 - dy);
                if (pieceAt(x, y) == mine) return true;
            }
        }
    }
    return false;
}

void MultiBuildOrder::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, handed_);
    outcomeFacts(out, solved_);
    flagFact(out, enoughFlag_);
}

bool MultiBuildOrder::testSolve(Engine& e) {
    if (state != State::Run) return false;
    e.setFlag(enoughFlag_);
    e.setFlag(solved_.flag);
    handed_.apply(e);
    finish();
    return true;
}

// For tests: "next" is the next click of a plain way of making the order right: a kind still wanted, the area
// with one in hand, then the way out that hands the order over. "hand" and "exit" are the two ways out.
bool MultiBuildOrder::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    const auto middle = [&](const Rect& r) { return middlePoint(r, x, y); };
    if (name == "hand") return middle(handSpot_);
    if (name == "exit") return middle(exitSpot_);
    if (name != "next" || state != State::Run || stage_ != Stage::Idle) return false;
    if (closeUp_ >= 0) return middle(kinds_[size_t(closeUp_)].home);  // (the close-up put away)
    if (held_ >= 0) return middle(area_);
    for (size_t i = 0; i < kinds_.size(); ++i) {
        const Kind& k = kinds_[i];
        if (k.role == 0 && k.must > 0 && countOf(i) < k.must) return middle(k.home);
    }
    return middle(handSpot_);
}

// A board's name as the planning facts write it: its spaces as "_", so that it stays one word.
static std::string boardName(const std::string& key) {
    std::string out = key;
    std::replace(out.begin(), out.end(), ' ', '_');
    return out;
}

void HandInBuildPuzzle::facts(std::vector<Fact>& out) const {
    // (Solved or failed only if it can be handed in, by its button or on its last piece: a board with neither is
    // left by a way out, and what it brings about is up to the scene's other records.)
    const bool ends = !submitSpot_.empty() || endsByItself_;
    if (ends && solved_.change.scene != kNoScene) out.push_back({'s', solved_.change.scene, 1, ""});
    if (ends && solved_.flag.label != kNoFlag) out.push_back({'f', solved_.flag.label, solved_.flag.value, ""});
    // (The flag set while the zones hold what the recipes want, before the puzzle is handed in.)
    if (solvedFlag_ != kNoFlag) out.push_back({'f', solvedFlag_, 1, ""});
    if (ends && failed_.change.scene != kNoScene) out.push_back({'s', failed_.change.scene, 1, "failed"});
    for (const WayOut& w : ways_) {
        exitFacts(out, w);
    }
}

bool HandInBuildPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    isSolved_ = true;
    state = State::Trigger;
    execute(e);
    return true;
}

// For tests: "piece:N" is the middle of piece N on the shelf, "zone:N" of zone N, "scoop:N" of scoop N,
// "submit" and "clear" the buttons, "exit" the first way out; "next", the next click of a plain way of filling
// the zones by their recipes, in order (worked out afresh from the board each time).
bool HandInBuildPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name == "next") return nextClick(x, y);
    // (A way out asked for: the zones are filled by their recipes first, without handing the puzzle in, as a
    // scene the way leads to may test what was put in, as the tea's pot does.)
    if ((name.rfind("exit:", 0) == 0 || name.rfind("exitflag:", 0) == 0) && nextClick(x, y, false)) return true;
    if (wayNamed(ways_, name, x, y)) return true;
    const Rect* r = nullptr;
    const auto numbered = [&](const char* prefix) -> int {
        int n = 0;
        return numberAfter(name, prefix, n) ? n : -1;
    };
    if (name == "submit") r = &submitSpot_;
    else if (name == "clear") r = &clearSpot_;
    else if (name == "exit" && !ways_.empty()) r = &ways_[0].area;
    else if (int i = numbered("piece:"); i >= 0 && size_t(i) < defined_) r = &pieces_[size_t(i)].live;
    else if (int j = numbered("zone:"); j >= 0 && size_t(j) < zones_.size()) r = &zones_[size_t(j)].area;
    else if (int k = numbered("scoop:"); k >= 0 && size_t(k) < scoops_.size()) r = &scoops_[size_t(k)].dest;
    return middlePoint(r, x, y);
}

// For tests: "recipe", each zone's wants as zone:piece*quantity (mode), and "placed", the number placed.
std::string HandInBuildPuzzle::testText(const std::string& name) const {
    if (name == "placed") return std::to_string(placedCount_);
    if (name != "recipe") return "";
    std::string out;
    for (size_t z = 0; z < zones_.size(); ++z) {
        for (const Ingredient& g : zones_[z].recipe) {
            if (!out.empty()) out.push_back(' ');
            out += std::to_string(z) + ":" + std::to_string(g.piece) + "*" + std::to_string(g.quantity) + "(" +
                   std::to_string(g.mode) + ")";
        }
    }
    return out;
}

// A plain way of solving: a close-up up is clicked away (taking its piece); a wrong mix is emptied; the first
// zone short of its recipe is fed the piece it wants (with the scoop that piece needs, which is taken first);
// once every recipe is met, the puzzle is handed in.
bool HandInBuildPuzzle::nextClick(int32_t& x, int32_t& y, bool handIn) const {
    if (state != State::Run || isSolved_ || pressed_ != Button::None) return false;
    if (closeUp_ >= 0) return middleOf(pieces_[size_t(closeUp_)].live, x, y) || middleOf(zones_.empty() ? Rect{} : zones_[0].area, x, y);
    int32_t wrong = 0;
    for (const Zone& z : zones_) wrong += z.wrong;
    if (wrong > 0 && held_ < 0) return middleOf(clearSpot_, x, y);
    // The zone to feed and the piece it wants.
    for (size_t zi = 0; zi < zones_.size(); ++zi) {
        const Zone& z = zones_[zi];
        for (size_t g = 0; g < z.recipe.size(); ++g) {
            const Ingredient& want = z.recipe[g];
            if (z.counts[g] >= int32_t(want.quantity)) continue;
            if (held_ >= 0) {
                // Something in hand: into this zone if it is what is wanted, else back to the shelf.
                if (pieces_[size_t(held_)].source == want.piece) return middleOf(z.area, x, y);
                return middleOf(pieces_[size_t(held_)].dest, x, y);
            }
            if (want.piece < 0 || size_t(want.piece) >= defined_) return false;
            const Piece& p = pieces_[size_t(want.piece)];
            const bool needsScoop = p.drag.empty() || !p.scoops.empty();
            if (needsScoop) {
                const bool fits = scoop_ >= 0 && (p.scoops.empty() || std::find(p.scoops.begin(), p.scoops.end(), scoop_) != p.scoops.end());
                if (!fits) {
                    const int16_t which = p.scoops.empty() ? 0 : p.scoops.front();
                    if (which < 0 || size_t(which) >= scoops_.size()) return false;
                    return middleOf(scoops_[size_t(which)].dest, x, y);
                }
            }
            return pointOn(want.piece, x, y);
        }
    }
    if (held_ >= 0) return middleOf(pieces_[size_t(held_)].dest, x, y);
    if (handIn && !submitSpot_.empty() && placedCount_ >= int32_t(needed_)) return middleOf(submitSpot_, x, y);
    return false;
}

// For tests: a point where a click takes piece i and no piece in front of it: its middle if that is free, else
// the first such point of a grid over it (as a shelf's pieces overlap).
bool HandInBuildPuzzle::pointOn(int16_t i, int32_t& x, int32_t& y) const {
    const Rect& r = pieces_[size_t(i)].live;
    if (!middleOf(r, x, y)) return false;
    if (pieceUnder(x, y) == i) return true;
    for (int32_t py = r.top + 2; py < r.bottom; py += 4) {
        for (int32_t px = r.left + 2; px < r.right; px += 4) {
            if (pieceUnder(px, py) == i) {
                x = px, y = py;
                return true;
            }
        }
    }
    return middleOf(r, x, y);
}

bool HandInBuildPuzzle::middleOf(const Rect& r, int32_t& x, int32_t& y) {
    if (r.empty()) return false;
    middlePoint(r, x, y);
    return true;
}

void DropTestBuildPuzzle::facts(std::vector<Fact>& out) const {
    // (The win only where the record's switch lets the win test run, the second outcome only with its count test
    // on besides; each piece's flag apart, labeled, as which pieces are placed is the player's choice.)
    for (const SoundedOutcome* o : {&won_, &second_}) {
        if (winSwitch_ == 0xFFFF || (o == &second_ && !countTest_)) continue;
        if (o->change.scene != kNoScene) out.push_back({'s', o->change.scene, 1, ""});
        if (o->flag.label != kNoFlag) out.push_back({'f', o->flag.label, o->flag.value, ""});
    }
    for (size_t i = 0; i < first_.size(); ++i) {
        if (first_[i].flag >= 0) out.push_back({'f', first_[i].flag, 1, "placed" + std::to_string(i)});
    }
    for (const ExitZone& z : exits_) exitFacts(out, z.outcome);
    // (A board kept under a name, which a Goldberg record reads: laid out here, piece by
    // piece, as the player chooses.)
    if (!key_.empty()) {
        out.push_back({'L', 0, 1, "lay:" + boardName(key_)});
        // (And each piece that comes from the inventory: its number, and the item carried for it.)
        for (size_t i = 0; i < first_.size(); ++i) {
            if (first_[i].item != 0xFFFF) out.push_back({'L', int32_t(i), int32_t(first_[i].item), "piece:" + boardName(key_)});
        }
    }
}

// For tests: piece flags are set as if each were placed, and the puzzle is ended. Where winSwitch_ keeps the
// in-game win test off, the exit zones' outcome flags are also set so that dependent records in the same scene
// (such as the ones that set the "placed" group flags and navigate to the next scene) fire in the same tick.
bool DropTestBuildPuzzle::testSolve(Engine& e) {
    if (state != State::Run || ending_) return false;
    held_ = -1;
    for (const Piece& p : pieces_) {
        if (p.flag >= 0) e.setFlag({int16_t(p.flag), 1});
    }
    if (winSwitch_ == 0xFFFF) {
        for (const ExitZone& z : exits_)
            if (z.outcome.flag.label != kNoFlag) e.setFlag(z.outcome.flag);
        finish();
        return true;
    }
    if (solvedFlag_ != 0xFFFF) e.setFlag({int16_t(solvedFlag_), 1});
    end(e, won_);
    return true;
}

// For tests and the self-play aid: "piece:N" is where piece N is (its close-up when shown), "zone:N" the middle
// of zone N; "next" the next click toward every recipe met (the held piece's zone, or a piece a recipe wants
// that is not in it). The text "board" is each piece's zone.
bool DropTestBuildPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (state != State::Run || ending_) return false;
    Rect r;
    if (int asked = 0; numberAfter(name, "piece:", asked)) {
        const size_t i = size_t(asked);
        if (i >= pieces_.size()) return false;
        r = pieces_[i].state == kShown ? pieces_[i].r[5] : pieces_[i].place;
    } else if (int asked = 0; numberAfter(name, "zone:", asked)) {
        const size_t i = size_t(asked);
        if (i >= zones_.size()) return false;
        r = zones_[i].area;
    } else if (int asked = 0; numberAfter(name, "shelf:", asked)) {
        // (Where a held piece goes back to the shelf: its own place there.)
        const size_t i = size_t(asked);
        if (i >= pieces_.size()) return false;
        r = pieces_[i].r[1];
    } else if (name == "next" && engine_) {
        r = nextClick();
    } else if (name == "exit" && !exits_.empty()) {
        r = exits_[0].area;
    }
    if (r.empty()) return false;
    middlePoint(r, x, y);
    return true;
}

std::string DropTestBuildPuzzle::testText(const std::string& name) const {
    std::string out;
    // ("pieces": each piece's kind, state, zone, whether in use, the zone it fits and its
    // order, for looking into one.)
    if (name == "pieces") {
        for (size_t i = 0; i < pieces_.size(); ++i) {
            const Piece& p = pieces_[i];
            out += (out.empty() ? "" : " ") + std::to_string(i) + ":k" + std::to_string(p.kind) + "s" + std::to_string(p.state) + "z" +
                   std::to_string(p.zone) + (p.inUse ? "u" : "-") + "f" + std::to_string(p.fits) + "o" + std::to_string(p.order) +
                   (p.locked ? "L" : "");
        }
        return out + " held " + std::to_string(held_);
    }
    if (name != "board") return "";
    for (size_t i = 0; i < pieces_.size(); ++i) out += (out.empty() ? "" : " ") + std::to_string(i) + ":" + std::to_string(pieces_[i].zone);
    return out;
}

Rect DropTestBuildPuzzle::nextClick() const {
    if (held_ >= 0) {
        const Piece& p = pieces_[size_t(held_)];
        for (size_t z = 0; z < zones_.size(); ++z) {
            for (const Ingredient& g : zones_[z].recipe) {
                if (g.piece == p.order && g.count < g.needed && fitsZone(p, z)) return zones_[z].area;
            }
        }
        return p.r[1];
    }
    if (closeUp_ >= 0) return pieces_[size_t(closeUp_)].r[5];
    for (size_t z = 0; z < zones_.size(); ++z) {
        for (const Ingredient& g : zones_[z].recipe) {
            if (g.count >= g.needed) continue;
            for (const Piece& p : pieces_) {
                if (p.inUse && p.order == g.piece && p.zone != int(z) && !p.locked && p.kind != kLookOnly) return p.place;
            }
        }
    }
    return {};
}

void GoldbergPuzzle::facts(std::vector<Fact>& out) const {
    flagFact(out, first_);
    flagFact(out, other_);
    // (A numbered-scene outcome film — the record navigates to it directly via changeSceneOn:
    // report the scene change.)
    for (const Outcome& o : outcomes_) {
        const std::string& f = o.film;
        if (f.size() <= 1 || (f[0] != 's' && f[0] != 'S')) continue;
        if (!std::all_of(f.begin() + 1, f.end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
        std::string when = "board:" + boardName(key_) + ":";
        bool first = true;
        for (const auto& [zone, piece] : o.wants) {
            when += (first ? "" : "&") + std::to_string(zone) + "=" + std::to_string(piece);
            first = false;
        }
        out.push_back({'s', std::atoi(f.c_str() + 1), 1, when});
    }
}

// (Each outcome's film under the board it wants: "board:" and the board's name (spaces as "_"), then each zone and
// the piece it wants there, "z=p" joined by "&", -1 for none. Taken by the first outcome whose board holds, which
// the planner does not weigh.)
std::vector<std::pair<std::string, std::string>> GoldbergPuzzle::namedScenes() const {
    std::vector<std::pair<std::string, std::string>> films;
    for (const Outcome& o : outcomes_) {
        if (o.film.empty()) continue;
        std::string when = "board:" + boardName(key_) + ":";
        bool first = true;
        for (const auto& [zone, piece] : o.wants) {
            when += (first ? "" : "&") + std::to_string(zone) + "=" + std::to_string(piece);
            first = false;
        }
        films.emplace_back(o.film, when);
    }
    return films;
}

}  // namespace
}  // namespace krol::game
