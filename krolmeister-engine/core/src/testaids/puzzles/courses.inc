// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/courses.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void MirrorLightPuzzle::facts(std::vector<Fact>& out) const {
    for (const Zone& z : host_.zones) {
        if (z.leaves() && z.scene != kNoScene) out.push_back({'s', z.scene, 1, ""});
        if ((z.kind == Zone::kSetFlag || z.kind == Zone::kLeaveWithFlag) && z.sets.label != kNoFlag) out.push_back({'f', z.sets.label, z.sets.value, ""});
    }
}

bool MirrorLightPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    for (const Zone& z : host_.zones) {
        if (!z.leaves()) continue;
        ZoneHost::leave(e, z);
        finish();
        return true;
    }
    return false;
}

// For tests: "mirror:N" is the middle of mirror N; the text "angle:N" its angle in tenths of a degree,
// "corners" how many times the beam turns, and "end" where it comes to rest.
bool MirrorLightPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("turn" is a mirror that is not yet at the angle a search found for it, to hold the button on; there is
    // none once every mirror is, or if the search found no way.)
    if (name == "turn" && state == State::Run) {
        if (!searched_) {
            searched_ = true;
            found_ = search();
        }
        if (!found_) return false;
        for (size_t i = 0; i < mirrors_.size(); ++i) {
            if (std::fabs(mirrors_[i].angle - wanted_[i]) <= kStepDegrees * 0.6) continue;
            middlePoint(mirrors_[i].wall.area, x, y);
            return true;
        }
        return false;
    }
    int asked = 0;
    if (!numberAfter(name, "mirror:", asked)) return false;
    const size_t n = size_t(asked);
    if (n >= mirrors_.size()) return false;
    middlePoint(mirrors_[n].wall.area, x, y);
    return true;
}

std::string MirrorLightPuzzle::testText(const std::string& name) const {
    if (int asked = 0; numberAfter(name, "angle:", asked)) {
        const size_t n = size_t(asked);
        return n < mirrors_.size() ? std::to_string(int(std::lround(mirrors_[n].angle * 10))) : "";
    }
    if (name == "corners") return std::to_string(path_.size() > 2 ? path_.size() - 2 : 0);
    // ("target": every place that ends the puzzle once the beam rests in it, with the flag it waits on
    // and the time of rest; "wanted": the angles a search found, in tenths of a degree.)
    if (name == "target") {
        std::string out;
        for (const Zone& z : host_.zones) {
            if (z.kind != Zone::kLeaveAfterRest) continue;
            out += std::to_string(z.area.left) + "," + std::to_string(z.area.top) + "-" + std::to_string(z.area.right) + "," + std::to_string(z.area.bottom) +
                   " when " + std::to_string(z.when.label) + "=" + std::to_string(int(z.when.value)) + " rest " + std::to_string(z.restMs) + "; ";
        }
        return out;
    }
    if (name == "wanted") {
        std::string out;
        for (double a : wanted_) out += std::to_string(int(std::lround(a * 10))) + " ";
        return out;
    }
    if (name == "end") return std::to_string(int(std::lround(beam_.x))) + "," + std::to_string(int(std::lround(beam_.y)));
    return "";
}

bool MirrorLightPuzzle::search() const {
    std::vector<double> angles;
    for (const Mirror& m : mirrors_) angles.push_back(m.angle);
    std::vector<bool> settled(mirrors_.size(), false);
    if (!settle(angles, settled, 0)) return false;
    wanted_ = angles;
    return true;
}

// Mirror by mirror along the beam: for the mirror the beam last met that can turn and is not yet settled,
// each of its angles is tried; an angle that brings the beam to the target ends the search, and one that
// sends it on to a mirror not yet met is gone on from (a few of each such, spread over their range).
bool MirrorLightPuzzle::settle(std::vector<double>& angles, std::vector<bool>& settled, int depth) const {
    const Flight now = fly(angles);
    if (onTarget(now)) return true;
    if (depth > int(mirrors_.size())) return false;
    int turn = -1;
    for (size_t k = now.met.size(); k-- > 0;) {
        const int m = now.met[k];
        if (!settled[size_t(m)] && mirrors_[size_t(m)].least != mirrors_[size_t(m)].most) {
            turn = m;
            break;
        }
    }
    if (turn < 0) return false;
    const Mirror& m = mirrors_[size_t(turn)];
    const double kept = angles[size_t(turn)];
    std::map<int, std::vector<double>> onward;  // by the mirror met next: the angles that send the beam there
    const double start = m.start, step = kStepDegrees;
    for (double a = start - std::floor((start - m.least) / step) * step; a <= m.most; a += step) {
        angles[size_t(turn)] = a;
        const Flight f = fly(angles);
        if (onTarget(f)) return true;
        // What it meets after this mirror.
        for (size_t k = 0; k + 1 < f.met.size(); ++k) {
            if (f.met[k] == turn && f.met[k + 1] != turn) {
                onward[f.met[k + 1]].push_back(a);
                break;
            }
        }
    }
    settled[size_t(turn)] = true;
    for (const auto& [nextMirror, list] : onward) {
        if (settled[size_t(nextMirror)]) continue;
        for (int pick = 0; pick < 5; ++pick) {
            angles[size_t(turn)] = list[std::min(list.size() - 1, list.size() * size_t(2 * pick + 1) / 10)];
            if (settle(angles, settled, depth + 1)) return true;
        }
    }
    settled[size_t(turn)] = false;
    angles[size_t(turn)] = kept;
    return false;
}

MirrorLightPuzzle::Flight MirrorLightPuzzle::fly(const std::vector<double>& angles) const {
    std::vector<LineWall> walls(mirrors_.size());
    MovingThing beam;
    for (size_t i = 0; i < mirrors_.size(); ++i) {
        walls[i].area = mirrors_[i].wall.area;
        walls[i].way = angles[i] * kPi / 180;
        beam.walls.push_back(&walls[i]);
    }
    for (size_t i = 0; i < host_.zones.size(); ++i) {
        if (host_.zones[i].kind == Zone::kBlock && host_.zones[i].on) beam.walls.push_back(&host_.blocks[i]);
    }
    beam.x = startX_;
    beam.y = startY_;
    beam.setHeading(startAngle_ * kPi / 180);
    beam.speed = kBeamSpeed;
    Flight out;
    for (int step = 0; step < 400 && beam.speed != 0; ++step) {
        beam.hit = false;
        beam.tick(1.0);
        for (size_t i = 0; i < walls.size(); ++i) {
            if (walls[i].bounces == 0) continue;
            walls[i].bounces = 0;
            if (out.met.empty() || out.met.back() != int(i)) out.met.push_back(int(i));
        }
        if (beam.x < -40 || beam.y < -40 || beam.x > 700 || beam.y > 500) break;
    }
    out.x = beam.x;
    out.y = beam.y;
    return out;
}

bool MirrorLightPuzzle::onTarget(const Flight& f) const {
    for (const Zone& z : host_.zones) {
        if (z.kind == Zone::kLeaveAfterRest && z.area.contains(int32_t(std::lround(f.x)), int32_t(std::lround(f.y)))) return true;
    }
    return false;
}

void MiniGolfPuzzle::facts(std::vector<Fact>& out) const {
    for (const Zone& z : host_.zones) {
        if (z.kind == Zone::kSetFlag && z.sets.label != kNoFlag) out.push_back({'f', z.sets.label, z.sets.value, ""});
        if (!z.leaves()) continue;
        sceneFact(out, z);
        if (z.kind == Zone::kLeaveWithFlag && z.sets.label != kNoFlag) out.push_back({'f', z.sets.label, z.sets.value, ""});
    }
}

bool MiniGolfPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    for (const Zone& z : host_.zones) {
        if (!z.leaves()) continue;
        ZoneHost::leave(e, z);
        finish();
        return true;
    }
    return false;
}

// For tests: "next" is where to click now: anywhere on the tee while the ball is to be set down, and while
// aiming the point that sends the ball nearest the cup, found by trying strikes on a copy of the course.
// The text "state" is placing, aiming or moving; "ball" the ball's place on the plan; "strokes" the count.
bool MiniGolfPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name != "next" || state != State::Run) return false;
    if (stage_ == Stage::Placing) {
        toScreen((tee_.left + tee_.right) / 2.0, (tee_.top + tee_.bottom) / 2.0, x, y);
        return true;
    }
    if (stage_ != Stage::Aiming) return false;
    double best = 1e18;
    bool any = false;
    for (int a = 0; a < 120; ++a) {
        for (int power = 1; power <= 10; ++power) {
            const double way = a * 2 * kPi / 120, length = power * 20.0;
            // The pointer lies behind the ball.
            const double px = ball_.x - length * std::cos(way), py = ball_.y + length * std::sin(way);
            int32_t sx = 0, sy = 0;
            toScreen(px, py, sx, sy);
            if (sx < 4 || sy < 4 || sx >= viewW_ - 4 || sy >= viewH_ - 4) continue;
            // (The strike as the click would make it, from the point's own whole numbers.)
            double bx = 0, by = 0;
            toPlan(sx, sy, bx, by);
            const double miss = tryStrike(ball_.x - bx, ball_.y - by);
            if (miss < best) {
                best = miss;
                x = sx;
                y = sy;
                any = true;
            }
        }
    }
    // (No strike of those goes in: every second point of the screen round the ball is tried, until one
    // does. A hole that only a strike off a bank goes into is missed by the coarser ring of tries. What is
    // found is kept for as long as the ball lies where it does.)
    if (any && best > 0) {
        if (fineFor_ == std::make_pair(ball_.x, ball_.y)) {
            if (fineX_ >= 0) x = fineX_, y = fineY_;
            return true;
        }
        fineFor_ = {ball_.x, ball_.y};
        fineX_ = fineY_ = -1;
        int32_t bx = 0, by = 0;
        toScreen(ball_.x, ball_.y, bx, by);
        (void)bx;
        (void)by;
        for (int32_t sy = 4; sy < viewH_ - 4 && fineX_ < 0; sy += 2) {
            for (int32_t sx = 4; sx < viewW_ - 4; sx += 2) {
                double px = 0, py = 0;
                toPlan(sx, sy, px, py);
                if (tryStrike(ball_.x - px, ball_.y - py) > 0) continue;
                fineX_ = x = sx;
                fineY_ = y = sy;
                break;
            }
        }
    }
    return any;
}

std::string MiniGolfPuzzle::testText(const std::string& name) const {
    if (name == "state") return stage_ == Stage::Placing ? "placing" : stage_ == Stage::Aiming ? "aiming" : "moving";
    if (name == "ball") return std::to_string(int(std::lround(ball_.x))) + "," + std::to_string(int(std::lround(ball_.y)));
    if (name == "strokes") return std::to_string(strokes_);
    return "";
}

// For the test's search only: a strike played out on a copy of the ball, with the sand, the slopes, the
// pipes and the cup taken from the zones as they stand. Gives how far from the cup the ball ends (zero if
// it drops).
double MiniGolfPuzzle::tryStrike(double ax, double ay) const {
    MovingThing ball = ball_;
    ball.pushX = ball.pushY = 0;
    ball.slowing = slowing_;
    strike(ball, ax, ay);
    const Zone* cup = nullptr;
    for (const Zone& z : host_.zones) {
        if (z.leaves() && !cup) cup = &z;
    }
    if (!cup) return 1e18;
    // (Game 12's zones are asked by the engine's own place test, so the search sees the strikes the play does.)
    const auto inside = [&](const Zone& z) {
        const bool place = ball.solidPixels ? host_.holdsWholeThing(z, ball) : z.area.contains(int32_t(std::lround(ball.x)), int32_t(std::lround(ball.y)));
        return place && std::fabs(ball.speed) >= z.least && std::fabs(ball.speed) <= z.most;
    };
    for (int tick = 0; tick < 3000 && ball.speed != 0; ++tick) {
        ball.slowing = slowing_;
        ball.pushX = ball.pushY = 0;
        for (const Zone& z : host_.zones) {
            if (!inside(z)) continue;
            if (z.kind == Zone::kSlow) ball.slowing += z.amount;
            if (z.kind == Zone::kSlope) {
                ball.pushX += z.amount * std::cos(z.outAngle * kPi / 180);
                ball.pushY += z.amount * std::sin(z.outAngle * kPi / 180);
            }
            if (z.kind == Zone::kCarry) {
                ball.x = (z.outArea.left + z.outArea.right) / 2.0;
                ball.y = (z.outArea.top + z.outArea.bottom) / 2.0;
                if (z.outAngle == -2) ball.setHeading(ball.heading - kPi);
                else if (z.outAngle != -1) ball.setHeading(z.outAngle * kPi / 180);
                if (z.outSpeed != -1) ball.setSpeed(z.outSpeed);
            }
        }
        ball.tick(1.0);
        // (In by any place that leads where the cup leads: a hole may have more than one such. A place
        // that ends the hole somewhere else is no cup.)
        for (const Zone& z : host_.zones) {
            if (z.leaves() && z.scene == cup->scene && inside(z)) return 0;
        }
    }
    return farFromCup(*cup, ball.x, ball.y);
}

// For the test's search only: how far a place is from the cup by the open ground, going round the walls
// (worked out once, outward from the cup, over cells of five pixels); where no way is found, far, and
// farther the farther off it is in a straight line.
double MiniGolfPuzzle::farFromCup(const Zone& cup, double x, double y) const {
    constexpr int32_t kCell = 5;
    const int32_t w = walls_.width / kCell, h = walls_.height / kCell;
    if (ground_.empty() && w > 0 && h > 0) {
        ground_.assign(size_t(w) * size_t(h), -1);
        std::vector<int32_t> queue;
        for (int32_t cy = cup.area.top / kCell; cy <= cup.area.bottom / kCell; ++cy) {
            for (int32_t cx = cup.area.left / kCell; cx <= cup.area.right / kCell; ++cx) {
                if (cx < 0 || cy < 0 || cx >= w || cy >= h) continue;
                ground_[size_t(cy * w + cx)] = 0;
                queue.push_back(cy * w + cx);
            }
        }
        for (size_t at = 0; at < queue.size(); ++at) {
            const int32_t cx = queue[at] % w, cy = queue[at] / w;
            static const int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
            for (int d = 0; d < 4; ++d) {
                const int32_t nx = cx + ox[d], ny = cy + oy[d];
                if (nx < 0 || ny < 0 || nx >= w || ny >= h || ground_[size_t(ny * w + nx)] != -1) continue;
                if (walls_.wall(nx * kCell + 2, ny * kCell + 2)) continue;
                ground_[size_t(ny * w + nx)] = ground_[size_t(queue[at])] + 1;
                queue.push_back(ny * w + nx);
            }
        }
    }
    const double straight = std::hypot(x - (cup.area.left + cup.area.right) / 2.0, y - (cup.area.top + cup.area.bottom) / 2.0);
    const int32_t cx = int32_t(x) / kCell, cy = int32_t(y) / kCell;
    if (cx < 0 || cy < 0 || cx >= w || cy >= h || ground_.empty() || ground_[size_t(cy * w + cx)] < 0) return 1e6 + straight;
    return ground_[size_t(cy * w + cx)] * double(kCell) + 1;
}

void SewingPuzzle::facts(std::vector<Fact>& out) const {
    for (const Zone& z : host_.zones) {
        if (z.kind == Zone::kSetFlag && z.sets.label != kNoFlag) out.push_back({'f', z.sets.label, z.sets.value, ""});
        if (!z.leaves()) continue;
        sceneFact(out, z);
        if (z.kind == Zone::kLeaveWithFlag && z.sets.label != kNoFlag) out.push_back({'f', z.sets.label, z.sets.value, ""});
    }
}

bool SewingPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    for (const Zone& z : host_.zones) {
        if (!z.leaves()) continue;
        ZoneHost::leave(e, z);
        finish();
        return true;
    }
    return false;
}

// For tests: the text "needle" is the needle's place on the cloth; the point "cloth" the middle of the
// cloth as shown.
bool SewingPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("steer" is where the pointer must be held to keep the needle on the seam: the seam is the part of
    // the seam zone's picture that is black, a little way ahead of the needle.)
    if (name == "steer" && state == State::Run) {
        y = (shown_.top + shown_.bottom) / 2;
        if (!running_) {
            x = (shown_.left + shown_.right) / 2;
            return true;
        }
        double want = needle_.x;
        for (const Zone& z : host_.zones) {
            if (z.kind != Zone::kSetFlag || z.shape.empty()) continue;
            const auto found = host_.pictures.find(z.shape);
            if (found == host_.pictures.end() || !found->second) continue;
            const Surface& shape = *found->second;
            const int32_t row = std::clamp(int32_t(std::lround(needle_.y)) + 6 - z.area.top, 0, shape.height - 1);
            // The black run nearest the needle, and its middle.
            int32_t best = -1, bestFar = 1 << 30;
            for (int32_t from = 0; from < shape.width;) {
                if ((shape.pixels[size_t(row) * size_t(shape.width) + size_t(from)] & 0x00F8FCF8u) != 0) {
                    ++from;
                    continue;
                }
                int32_t to = from;
                while (to + 1 < shape.width && (shape.pixels[size_t(row) * size_t(shape.width) + size_t(to + 1)] & 0x00F8FCF8u) == 0) ++to;
                const int32_t middle = (from + to) / 2 + z.area.left;
                const int32_t far = std::abs(middle - int32_t(std::lround(needle_.x)));
                if (far < bestFar) {
                    bestFar = far;
                    best = middle;
                }
                from = to + 1;
            }
            if (best >= 0) want = best;
        }
        x = std::clamp(downX_ - int32_t(std::lround(want - needleAtDown_)), shown_.left + 1, shown_.right - 2);
        return true;
    }
    if (name != "cloth") return false;
    middlePoint(shown_, x, y);
    return true;
}

std::string SewingPuzzle::testText(const std::string& name) const {
    return name == "needle" ? std::to_string(int(std::lround(needle_.x))) + "," + std::to_string(int(std::lround(needle_.y))) : "";
}

void DrivingPuzzle::facts(std::vector<Fact>& out) const {
    const auto zoneFacts = [&](const std::vector<Zone>& zones) {
        for (const Zone& z : zones) {
            // (With the flag the way off the map asks for, as a condition of the fact: game 16's snowmobile has
            // a way to 4710 open only while its flag holds, not always.)
            const std::string when = z.when.label != kNoFlag ? "2:" + std::to_string(z.when.label) + ":" + std::to_string(z.when.value) : "";
            if (z.leaves() && z.scene != kNoScene) out.push_back({'s', z.scene, 1, when});
            if ((z.kind == Zone::kSetFlag || z.kind == Zone::kLeaveWithFlag) && z.sets.label != kNoFlag) out.push_back({'f', z.sets.label, z.sets.value, ""});
        }
    };
    zoneFacts(host_.zones);
    for (const ObstacleKind& k : obstacleKinds_) zoneFacts(k.zones);
    if (chase_ && wonScene_ != kNoScene) out.push_back({'s', wonScene_, 1, ""});
    if (scrollingCourse_ && burstScene_ != kNoScene) out.push_back({'s', burstScene_, 1, ""});
    if (scrollingCourse_ && chase_ && lostScene_ != kNoScene) out.push_back({'s', lostScene_, 1, ""});
}

// For the automatic player, which cannot drive: the map is left by one of its parking places, picked by
// chance among those whose flags allow them, with the car put there; a chase is ended as won.
bool DrivingPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    if (chase_ && scrollingCourse_) {
        // (Every stage passed: their flags, then the chase's own flag and scene.)
        for (const Reading& r : readingsKept_.empty() ? readings_ : readingsKept_) {
            if (r.flag != kNoFlag) e.setFlag(r.flag, 1);
        }
        leave(e);
        if (lostFlag_ != kNoFlag) e.setFlag(lostFlag_, 1);
        SceneChange to;
        to.scene = lostScene_;
        e.changeScene(to);
        finish();
        return true;
    }
    if (chase_) {
        if (secondFlag_ != kNoFlag) e.setFlag(secondFlag_, 1);
        leave(e);
        SceneChange to;
        to.scene = wonScene_;
        e.changeScene(to);
        finish();
        return true;
    }
    std::vector<const Zone*> places;
    for (const Zone& z : host_.zones) {
        if (z.kind == Zone::kLeaveOnSpace && (z.when.label == kNoFlag || e.flag(z.when.label, z.when.value))) places.push_back(&z);
    }
    if (places.empty()) return false;
    const Zone& z = *places[krol::UniformInt<size_t>(0, places.size() - 1)(e.random())];
    car_.x = (z.area.left + z.area.right) / 2.0;
    car_.y = (z.area.top + z.area.bottom) / 2.0;
    car_.speed = 0;
    leave(e);
    ZoneHost::leave(e, z);
    finish();
    return true;
}

// For tests: the text "car" is the car's place on the map, "heading" its heading in degrees, "fuel" the
// fuel in thousandths, "damage" the tire's damage, "other" the other car's place, "stage" the chase's stage.
// The point "car" is the car on the screen.
bool DrivingPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("lead" is a point to drive at, a little way along the shortest way by road to where the chase next
    // wants the player: the first flag-setting zone of the player's list that would act now (in the first
    // stage only once the car is near it), and failing that the other car.)
    if (name == "lead" && chase_ && state == State::Run) {
        double gx = other_.x, gy = other_.y;
        Rect goal;
        for (const Zone& z : host_.zones) {
            if (z.kind != Zone::kSetFlag || z.area.empty() || z.when.label == kNoFlag || !flagNow_(z.when)) continue;
            if (z.sets.label != kNoFlag && flagNow_(z.sets)) continue;  // (already done)
            const double zx = (z.area.left + z.area.right) / 2.0, zy = (z.area.top + z.area.bottom) / 2.0;
            // (While the other car has to be kept in sight, the place is made for only once it is near.)
            if (stage_ == 0 && std::hypot(zx - car_.x, zy - car_.y) > 260) continue;
            gx = zx;
            gy = zy;
            goal = z.area;
            break;
        }
        // (On game 16's course, with no place to make for, along the trail the other snowmobile has taken, a
        // little way on from the stretch of it nearest the car (its first lap): the original lays no obstacle on
        // it, and the way straight at the other cuts through the trees.)
        const std::vector<PathPoint>& trail = onPathB_ ? pathB_ : pathA_;
        if (scrollingCourse_ && goal.empty() && !trail.empty()) {
            // (The trail's points across its laps, each lap shifted on by its last point less its first, up to
            // where the other is now.)
            const size_t count = trail.size();
            const double lapX = trail.back().x - trail.front().x, lapY = trail.back().y - trail.front().y;
            const long laps = lapX != 0 ? std::lround((other_.x - trail[std::min(pathAt_, count - 1)].x) / lapX) : 0;
            const size_t upTo = size_t(std::max<long>(laps, 0)) * count + std::min(pathAt_, count - 1);
            const auto pointAt = [&](size_t g, double& px, double& py) {
                px = trail[g % count].x + double(g / count) * lapX;
                py = trail[g % count].y + double(g / count) * lapY;
            };
            size_t nearest = 0;
            double best = 1e18, px = 0, py = 0;
            for (size_t g = 0; g <= upTo; ++g) {
                pointAt(g, px, py);
                const double d = std::hypot(px - car_.x, py - car_.y);
                if (d < best) best = d, nearest = g;
            }
            // (Far enough on, within the band kept clear round the trail, that the snowmobile cuts its bends and
            // gains on the other: the stages ask the player to keep close, and the other runs nearly as fast.)
            size_t on = nearest;
            for (pointAt(on, px, py); on < upTo && std::hypot(px - car_.x, py - car_.y) < 140; pointAt(++on, px, py)) {
            }
            gx = px;
            gy = py;
        }
        // (On game 16's course, round the rocks and trees that harm the snowmobile and the places that end the
        // ride, where a way round is seen; straight on where none is.)
        if (scrollingCourse_) {
            avoidDamage_ = true;
            avoidOther_ = 0xFFFE;
            // (Well clear where the course allows, closer where it is thick with obstacles.)
            bool round = false;
            for (const int32_t margin : {22, 12, 6, 0}) {
                blockMargin_ = margin;
                if ((round = wayTo(gx, gy, goal, x, y))) break;
            }
            avoidDamage_ = false;
            blockMargin_ = 0;
            avoidOther_ = 0;
            if (round) return true;
        }
        wayTo(gx, gy, goal, x, y);
        return true;
    }
    // ("pothole" is a point to drive at, a little way along the roads to the nearest place that harms the
    // tire, for a test of the tire bursting.)
    // ("to:" and a scene's number is a point to drive at, a little way along the roads to the nearest place
    // that leads to that scene as things stand; "at:" and the number is the car, when it stands in such a
    // place that waits for the space bar. For a play-through that drives itself.)
    if (int wanted = 0; (numberAfter(name, "to:", wanted) || numberAfter(name, "at:", wanted)) && state == State::Run) {
        std::vector<std::pair<double, const Zone*>> order;
        for (const Zone& z : host_.zones) {
            if (!z.leaves() || int(z.scene) != wanted || z.area.empty()) continue;
            if (z.when.label != kNoFlag && !flagNow_(z.when)) continue;
            if (name[0] == 'a') {
                if (z.kind == Zone::kLeaveOnSpace && z.area.contains(int32_t(std::lround(car_.x)), int32_t(std::lround(car_.y)))) return testPoint("car", x, y);
                continue;
            }
            order.emplace_back(std::hypot((z.area.left + z.area.right) / 2.0 - car_.x, (z.area.top + z.area.bottom) / 2.0 - car_.y), &z);
        }
        std::sort(order.begin(), order.end());
        if (std::getenv("KROL_DRIVE_SAY")) {
            std::fprintf(stderr, "to:%d: car at %.0f,%.0f; %zu places:", wanted, car_.x, car_.y, order.size());
            for (const auto& [d, z] : order) std::fprintf(stderr, " (%d,%d,%d,%d)", z->area.left, z->area.top, z->area.right, z->area.bottom);
            std::fprintf(stderr, "\n");
        }
        // (Round the other places first; through them only if there is no other way.)
        nearWhenSlow_ = true;
        blockMargin_ = 14;
        struct Far {
            bool& near;
            int32_t& margin;
            ~Far() {
                near = false;
                margin = 0;
            }
        } far{nearWhenSlow_, blockMargin_};
        for (int attempt = 0; attempt < 2; ++attempt) {
            avoidOther_ = attempt == 0 ? wanted : 0;
            for (const auto& [far, z] : order) {
                if (wayTo((z->area.left + z->area.right) / 2.0, (z->area.top + z->area.bottom) / 2.0, z->area, x, y)) {
                    avoidOther_ = 0;
                    return true;
                }
            }
        }
        avoidOther_ = 0;
        return false;
    }
    if (name == "pothole" && state == State::Run) {
        // (Round the car only the wall counts here too, or a car against a curb has no way on.)
        relaxNear_ = true;
        blockMargin_ = 14;
        struct Strict {
            bool& relax;
            int32_t& margin;
            ~Strict() {
                relax = false;
                margin = 0;
            }
        } strict{relaxNear_, blockMargin_};
        // (The nearest one that the roads lead to as they stand; once found it is kept to.)
        const auto middle = [](const Zone& z, double& mx, double& my) {
            mx = (z.area.left + z.area.right) / 2.0;
            my = (z.area.top + z.area.bottom) / 2.0;
        };
        double mx = 0, my = 0;
        // (Once the car is in it, the next one is made for, and not this one again straight away: the
        // tire is harmed by coming into one, not by standing in it.)
        if (pothole_ < host_.zones.size() && host_.zones[pothole_].area.contains(int32_t(std::lround(car_.x)), int32_t(std::lround(car_.y)))) {
            potholeBefore_ = pothole_;
            pothole_ = size_t(-1);
        }
        if (pothole_ < host_.zones.size()) {
            middle(host_.zones[pothole_], mx, my);
            if (wayTo(mx, my, host_.zones[pothole_].area, x, y)) return true;
        }
        std::vector<std::pair<double, size_t>> order;
        for (size_t i = 0; i < host_.zones.size(); ++i) {
            const Zone& z = host_.zones[i];
            if (z.kind != Zone::kDamage || z.area.empty() || i == potholeBefore_) continue;
            middle(z, mx, my);
            order.emplace_back(std::hypot(mx - car_.x, my - car_.y), i);
        }
        std::sort(order.begin(), order.end());
        for (const auto& [far, i] : order) {
            middle(host_.zones[i], mx, my);
            if (!wayTo(mx, my, host_.zones[i].area, x, y)) continue;
            pothole_ = i;
            return true;
        }
        return false;
    }
    // ("other" is the other car on the screen, for a test to drive after.)
    // ("park" is the middle of the first place to park, for a test to drive to; "parked" is the car once it
    // is in such a place, and nothing otherwise.)
    if (name == "park" || name == "parked") {
        for (const Zone& z : host_.zones) {
            if (z.kind != Zone::kLeaveOnSpace) continue;
            if (name == "parked") {
                if (!z.area.contains(int32_t(std::lround(car_.x)), int32_t(std::lround(car_.y)))) continue;
                return testPoint("car", x, y);
            }
            x = std::clamp((z.area.left + z.area.right) / 2 - viewX_, 2, std::max(viewW_ - 3, 2));
            y = std::clamp((z.area.top + z.area.bottom) / 2 - viewY_, 2, std::max(viewH_ - 3, 2));
            return true;
        }
        return false;
    }
    const MovingThing* thing = name == "car" ? &car_ : name == "other" && chase_ ? &other_ : nullptr;
    if (!thing) return false;
    x = std::clamp(int32_t(std::lround(thing->x)) - viewX_, 2, std::max(viewW_ - 3, 2));
    y = std::clamp(int32_t(std::lround(thing->y)) - viewY_, 2, std::max(viewH_ - 3, 2));
    return true;
}

std::string DrivingPuzzle::testText(const std::string& name) const {
    const auto at = [](const MovingThing& t) { return std::to_string(int(std::lround(t.x))) + "," + std::to_string(int(std::lround(t.y))); };
    if (name == "car") return at(car_);
    if (name == "other") return at(other_);
    if (name == "heading") return std::to_string(int(std::lround(car_.heading * 180 / kPi)));
    if (name == "fuel") return std::to_string(int(std::lround(fuelNow_ * 1000)));
    if (name == "damage") return std::to_string(car_.damage);
    // ("zone:" and a scene's number: every place of the map that leads to that scene, with its kind, where it
    // is, the flag it waits on and whether that holds now, and the speeds it takes.)
    if (int asked = 0; numberAfter(name, "zone:", asked)) {
        const int wanted = asked;
        std::string text;
        for (const Zone& z : host_.zones) {
            if (!z.leaves() || int(z.scene) != wanted) continue;
            text += (text.empty() ? "" : " ; ") + std::string("kind ") + std::to_string(z.kind) + " at " + std::to_string(z.area.left) + "," +
                    std::to_string(z.area.top) + "-" + std::to_string(z.area.right) + "," + std::to_string(z.area.bottom) + " when flag " +
                    std::to_string(z.when.label) + "=" + std::to_string(int(z.when.value)) +
                    (z.when.label == kNoFlag ? " (none)" : flagNow_(z.when) ? " (holds)" : " (does not hold)") + " speeds " +
                    std::to_string(z.least) + "-" + std::to_string(z.most);
        }
        return text;
    }
    // ("zones": how many zones of each kind the map has, as kind:count.)
    if (name == "zones") {
        std::map<int32_t, int> counts;
        for (const Zone& z : host_.zones) ++counts[z.kind];
        std::string text;
        for (const auto& [kind, count] : counts) text += (text.empty() ? "" : " ") + std::to_string(kind) + ":" + std::to_string(count);
        return text;
    }
    if (name == "stage") return std::to_string(stage_);
    return "";
}

bool DrivingPuzzle::wayTo(double gx, double gy, const Rect& goal, int32_t& x, int32_t& y) const {
    constexpr int32_t kCell = 6;
    // (With no picture of the walls, as game 16's course has none, the way is found over the map's picture with
    // only the course's zones in it.)
    const bool noWalls = walls_.solid.empty();
    int32_t mapW = noWalls ? (map_ ? map_->width : 0) : walls_.width, mapH = noWalls ? (map_ ? map_->height : 0) : walls_.height;
    if (noWalls && !map_) {
        // (Nor a map's picture: the course is as wide and long as its zones reach, those that run off it aside.)
        for (const Zone& z : host_.zones) {
            if (z.area.empty() || z.area.left < -1000 || z.area.right > 20000 || z.area.bottom > 20000) continue;
            mapW = std::max(mapW, z.area.right + 1);
            mapH = std::max(mapH, z.area.bottom + 1);
        }
    }
    // (And far enough to hold the place made for: game 16's way down the slope to 4710 is a strip across
    // the course's foot, 7230 points down, beyond its picture and its other zones, and no way to it was found.)
    if (noWalls && !goal.empty() && goal.bottom < 20000) mapH = std::max(mapH, goal.bottom + 1);
    // (On game 16's chase the way is looked for round the snowmobile, a window of the course about it: the other
    // snowmobile's trail runs far beyond the map's picture, and above its top.)
    int32_t ox = 0, oy = 0;
    if (avoidDamage_) {
        constexpr int32_t kReach = 400;
        ox = int32_t(car_.x) - kReach;
        oy = int32_t(car_.y) - kReach;
        mapW = mapH = 2 * kReach;
    }
    const int32_t w = mapW / kCell, h = mapH / kCell;
    if (w <= 0 || h <= 0) return false;  // (no map of the roads to find a way on)
    const int32_t sx = std::clamp((int32_t(car_.x) - ox) / kCell, 0, w - 1), sy = std::clamp((int32_t(car_.y) - oy) / kCell, 0, h - 1);
    const auto open = [&](int32_t cx, int32_t cy) {
        if (cx < 0 || cy < 0 || cx >= w || cy >= h) return false;
        const int32_t px = ox + cx * kCell + kCell / 2, py = oy + cy * kCell + kCell / 2;
        for (const Zone& z : host_.zones) {
            // (A way blocked now, or one that would be if the car were moving: its flag alone is asked.)
            // (And well clear of it, as of the walls.)
            // (Round the car itself no margin, on game 16's course: a snowmobile against a tree would
            // otherwise have every way out closed and be sent straight on into it.)
            const int32_t clear = avoidDamage_ && std::abs(cx - sx) <= 3 && std::abs(cy - sy) <= 3 ? 0 : blockMargin_;
            if (z.kind == Zone::kBlock && px >= z.area.left - clear && px <= z.area.right + clear && py >= z.area.top - clear &&
                py <= z.area.bottom + clear && (z.on || z.when.label == kNoFlag || flagNow_(z.when))) {
                return false;
            }
            // (Driving to a place, what harms the car is gone round as well: game 16's course is strewn with
            // rocks and trees that, hit often enough, end the ride.)
            // (One the car stands in already harms it no more: harm comes of coming into it.)
            if ((nearWhenSlow_ || avoidDamage_) && z.kind == Zone::kDamage && !z.area.empty() &&
                !(avoidDamage_ && z.area.contains(int32_t(std::lround(car_.x)), int32_t(std::lround(car_.y)))) && px >= z.area.left - clear && px <= z.area.right + clear &&
                py >= z.area.top - clear && py <= z.area.bottom + clear && (z.when.label == kNoFlag || flagNow_(z.when))) {
                return false;
            }
        }
        // (A way to one place does not lead through another place that would take the car off the map by
        // merely being driven into, unless the car stands in it already.)
        if (avoidOther_ && (std::abs(cx - sx) > 3 || std::abs(cy - sy) > 3)) {
            for (const Zone& z : host_.zones) {
                if (!z.leaves() || z.kind == Zone::kLeaveOnSpace || z.kind == Zone::kLeaveOnEnter || z.kind == Zone::kLeaveOnButton) continue;
                if (int(z.scene) == avoidOther_ || z.area.empty() || !z.area.contains(px, py)) continue;
                if (z.when.label != kNoFlag && !flagNow_(z.when)) continue;
                return false;
            }
        }
        // (Well clear of the walls, so that the way keeps to the middle of the road; but round the car itself
        // only the wall counts, or a car standing against a curb would have no way out of where it is.)
        // (That only for the drive to a place, which backs the car off when it is held up; a point merely
        // followed keeps to the middle of the road from the first.)
        const int32_t reach = (nearWhenSlow_ || relaxNear_) && std::abs(cx - sx) <= 5 && std::abs(cy - sy) <= 5 ? 0 : 8;
        for (int32_t oy = -reach; oy <= reach && !noWalls; oy += 4) {
            for (int32_t ox = -reach; ox <= reach; ox += 4) {
                if (walls_.wall(px + ox, py + oy)) return false;
            }
        }
        return true;
    };
    const int32_t tx = std::clamp((int32_t(gx) - ox) / kCell, 0, w - 1), ty = std::clamp((int32_t(gy) - oy) / kCell, 0, h - 1);
    // Outward from the goal, so that each cell learns its next step toward it.
    std::vector<int32_t> next(size_t(w) * size_t(h), -1);
    std::vector<int32_t> queue{ty * w + tx};
    next[size_t(ty * w + tx)] = ty * w + tx;
    // (On game 16's chase a point of the trail may lie among the obstacles laid since: the open cells nearest it
    // stand for it.)
    for (int32_t r = 1; avoidDamage_ && !open(tx, ty) && r <= 12 && queue.size() == 1; ++r) {
        for (int32_t cy = ty - r; cy <= ty + r; ++cy) {
            for (int32_t cx = tx - r; cx <= tx + r; ++cx) {
                if (std::max(std::abs(cx - tx), std::abs(cy - ty)) != r || !open(cx, cy) || next[size_t(cy * w + cx)] != -1) continue;
                next[size_t(cy * w + cx)] = cy * w + cx;
                queue.push_back(cy * w + cx);
            }
        }
    }
    // (A place to reach is reached anywhere in it: every open cell of it is a start for the search.)
    for (int32_t cy = std::max((goal.top - oy) / kCell, 0); !goal.empty() && cy <= std::min((goal.bottom - oy) / kCell, h - 1); ++cy) {
        for (int32_t cx = std::max((goal.left - ox) / kCell, 0); cx <= std::min((goal.right - ox) / kCell, w - 1); ++cx) {
            if (!open(cx, cy) || next[size_t(cy * w + cx)] != -1) continue;
            next[size_t(cy * w + cx)] = cy * w + cx;
            queue.push_back(cy * w + cx);
        }
    }
    // (A car that stands in the place already has arrived.)
    bool reached = next[size_t(sy * w + sx)] != -1;
    for (size_t at = 0; at < queue.size() && !reached; ++at) {
        const int32_t cx = queue[at] % w, cy = queue[at] / w;
        for (int d = 0; d < 8; ++d) {
            static const int ox[8] = {1, -1, 0, 0, 1, 1, -1, -1}, oy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
            const int32_t nx = cx + ox[d], ny = cy + oy[d];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h || next[size_t(ny * w + nx)] != -1) continue;
            const bool start = nx == sx && ny == sy;
            if (!start && !open(nx, ny)) continue;
            next[size_t(ny * w + nx)] = queue[at];
            queue.push_back(ny * w + nx);
            if (start) reached = true;
        }
    }
    double px = gx, py = gy;
    if (reached) {
        int32_t cell = sy * w + sx;
        // (Some way ahead while the car is going; right in front of it while it is held up, since the car
        // turns in sixteenths and a far point can keep it driving at a wall beside the way.)
        // (Only for the drive to a place: the other points are followed by a held pointer alone, with
        // nothing to back the car off, and a near point left the car crawling.)
        // (five cells: clear of the car itself)
        const int ahead = nearWhenSlow_ && std::fabs(car_.speed) < 20 ? 5 : 9;
        for (int step = 0; step < ahead && next[size_t(cell)] != cell; ++step) cell = next[size_t(cell)];
        px = ox + (cell % w) * kCell + kCell / 2.0;
        py = oy + (cell / w) * kCell + kCell / 2.0;
    }
    x = std::clamp(int32_t(std::lround(px)) - viewX_, 2, std::max(viewW_ - 3, 2));
    y = std::clamp(int32_t(std::lround(py)) - viewY_, 2, std::max(viewH_ - 3, 2));
    return reached;
}

// For the test's "lead" only: whether a flag has a value now (asked through the engine kept at the last
// frame), and a point on the screen some way along the shortest open way from the car to a place.
bool DrivingPuzzle::flagNow_(const Flag& f) const { return engine_ && engine_->flag(f.label, f.value); }

}  // namespace
}  // namespace krol::game
