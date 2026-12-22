// Part of the Krolmeister Project (2019-2026).

// Games 3's and 6's raycast maze (`raycast`, record 206, 198 bytes):
// a first-person maze built afresh each time it begins, walked through with the arrow keys or the mouse until an exit
// cell is reached. No other class walks a first-person maze, so it is a class of its own; the two games behave the
// same, their only difference the puzzle-mode value their key handling tests (13 in game 3, 14 in game 6), which here
// is the maze's own running state.
//
// Its parts: the record; the boot's RCPR (the six view rects, the start rect, the map's colors and the texture names)
// and RCLB (the light-switch floor and the themes), kept whole as BootData::raycastView and raycastThemes; the lighting
// table; the maze builder with its draws on the games' one C rand() stream (Engine::cRand); the set-up, the view and
// its tables, the per-frame step, the keys (Engine::windowsKey), the textures' shade levels, DrawMaze with its floors
// and ceilings, the map in the text box, and the exit, its sound and the end. The display's 16-bit pixels are
// Krolmeister's 5-6-5 form.

#include "../records/records_internal.h"
#include "puzzle.h"
#include "../../game/leftover.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace krol::game {

using namespace detail;

namespace {

// The games' float-to-integer conversion: truncation toward zero; a value out of range gives the indefinite integer.
int32_t ftol(double v) {
    if (!(v > -9.2e18 && v < 9.2e18)) return INT32_MIN;
    return int32_t(uint32_t(uint64_t(int64_t(v))));
}

uint32_t bytesU32(const Bytes& b, size_t at) { return at + 4 <= b.size() ? le32(b.data() + at) : 0u; }
uint16_t bytesU16(const Bytes& b, size_t at) { return at + 2 <= b.size() ? le16(b.data() + at) : uint16_t(0); }
uint8_t bytesU8(const Bytes& b, size_t at) { return at < b.size() ? b[at] : uint8_t(0); }
std::string bytesText(const Bytes& b, size_t at, size_t n) {
    std::string s;
    for (size_t i = 0; i < n && at + i < b.size() && b[at + i] != 0; ++i) s += char(b[at + i]);
    return s;
}

// The lighting table, 8 levels of ceiling, floor, wall top, wall middle and wall bottom shade (equal in both games).
constexpr uint8_t kLighting[8][5] = {{0, 0, 0, 0, 1}, {0, 1, 0, 0, 1}, {0, 2, 0, 1, 2}, {1, 3, 0, 2, 4},
                                     {2, 4, 2, 3, 5}, {3, 5, 3, 4, 5}, {4, 6, 4, 5, 6}, {5, 6, 5, 6, 7}};

// The map words.
constexpr uint32_t kWall = 0x1000000, kRecessVertical = 0x2000000, kRecessHorizontal = 0x4000000, kDoor = 0x8000000,
                   kSeeThrough = 0x10000000, kMasked = 0x20000000, kBorder = 0x1010101;
// The key color in the 16-bit form (pure green).
constexpr uint16_t kKey565 = 0x07E0;

// One theme of RCLB.
struct RaycastTheme {
    std::string name;
    std::array<int32_t, 10> walls{}, doors{}, transparent{}, objects{};
    std::array<int16_t, 10> floors{}, exitFloors{}, ceilings{}, objectHeights{};
    int16_t lighting = 0, lightSwitch = 0, transparentDensity = 0, objectDensity = 0, doorDensity = 0;
};

// The 166 x 166 maps the maze is drawn from, row-major.
struct RaycastMaps {
    static constexpr int kSide = 166;
    std::vector<uint32_t> wall, info;
    std::vector<uint16_t> floor, ceiling, wallLight, wallLightKept, fcLight, fcLightKept, height;
    static size_t at(int r, int c) { return size_t(r) * kSide + size_t(c); }
};

// The maze builder (CRayCastLevelBuilder), its steps in the original's order and its draws on
// the shared rand() stream in the original's order: one per carved step; per quadrant the theme, the four wall picks,
// the floor and the ceiling; transparent walls (per wall its side, two per try, its id), object walls (the same), doors
// (per door its side and its shift, two per try, its id), the light switch (two per try); last the exit floor.
class RaycastBuilder {
public:
    RaycastBuilder(Engine& e, const std::vector<RaycastTheme>& themes, uint16_t switchFloor)
        : e_(e), themes_(themes), switchFloor_(switchFloor) {}

    // Builds a maze of width x height cells into the maps; false, with the reason, where the original stops with a
    // fatal error.
    bool generate(int width, int height, int wallH, RaycastMaps& maps) {
        W_ = width;
        H_ = height;
        wallH_ = wallH;
        hw_ = 2 * W_ + 1;
        hh_ = 2 * H_ + 1;
        FW_ = 2 * hw_;
        FH_ = 2 * hh_;
        cells_ = FW_ * FH_;
        k_ = float(cells_) / 1764.0f;
        // 1. The global maps cleared, their heights 128 x wallH, their outer rows and columns the border.
        const size_t all = size_t(RaycastMaps::kSide) * RaycastMaps::kSide;
        maps.wall.assign(all, 0);
        maps.info.assign(all, 0);
        maps.floor.assign(all, 0);
        maps.ceiling.assign(all, 0);
        maps.wallLight.assign(all, 0);
        maps.wallLightKept.assign(all, 0);
        maps.fcLight.assign(all, 0);
        maps.fcLightKept.assign(all, 0);
        maps.height.assign(all, uint16_t(128 * wallH_));
        for (int i = 0; i < RaycastMaps::kSide; ++i) {
            maps.wall[RaycastMaps::at(0, i)] = maps.wall[RaycastMaps::at(RaycastMaps::kSide - 1, i)] = kBorder;
            maps.wall[RaycastMaps::at(i, 0)] = maps.wall[RaycastMaps::at(i, RaycastMaps::kSide - 1)] = kBorder;
        }
        // 2. The cells, the half walls and the local full maps.
        mazeCells_.assign(size_t(W_) * H_, 0);
        half_.assign(size_t(hw_) * hh_, 0);
        wall_.assign(size_t(cells_), 0);
        info_.assign(size_t(cells_), 0);
        floor_.assign(size_t(cells_), 0);
        ceiling_.assign(size_t(cells_), 0);
        wallLight_.assign(size_t(cells_), 0);
        fcLight_.assign(size_t(cells_), 0);
        height_.assign(size_t(cells_), uint16_t(128 * wallH_));
        // 3. Every cell walled on its four sides (1 toward row + 1, 2 toward row - 1, 4 toward column + 1, 8 toward
        // column - 1).
        for (uint16_t& c : mazeCells_) c |= 0xf;
        carve();
        halfWalls();
        fullMaps();
        // 7. The theme count; the floors and ceilings unfilled.
        themeCount_ = 0;
        for (const RaycastTheme& t : themes_) {
            if (!t.name.empty()) ++themeCount_;
        }
        std::fill(floor_.begin(), floor_.end(), uint16_t(0xffff));
        std::fill(ceiling_.begin(), ceiling_.end(), uint16_t(0xffff));
        // 8. The quadrants (truncating), a theme written in each, then the exit floor with the fourth's theme.
        qc_ = std::max(2, ftol(FW_ / 2.0 + 0.5));
        qr_ = std::max(2, ftol(FH_ / 2.0 + 0.5));
        bc_ = std::max(1, ftol(qc_ / 2.0 + 0.5));
        br_ = std::max(1, ftol(qr_ / 2.0 + 0.5));
        if (!writeTheme(0, 0, 1) || !writeTheme(0, qc_, 2) || !writeTheme(qr_, 0, 3) || !writeTheme(qr_, qc_, 4)) return false;
        if (!exitFloor()) return false;
        startAngleFromMap();
        // 11. Each local row copied into the 166-wide globals.
        for (int r = 0; r < FH_; ++r) {
            for (int c = 0; c < FW_; ++c) {
                const size_t g = RaycastMaps::at(r, c), l = local(r, c);
                maps.wall[g] = wall_[l];
                maps.floor[g] = floor_[l];
                maps.ceiling[g] = ceiling_[l];
                maps.info[g] = info_[l];
                maps.wallLight[g] = maps.wallLightKept[g] = wallLight_[l];
                maps.fcLight[g] = maps.fcLightKept[g] = fcLight_[l];
                maps.height[g] = height_[l];
            }
        }
        // 12. (The wall height and the eye factor 5.5 are set by the maze; see
        //     RaycastPuzzle::begin.) Validated: no wall
        // value 1, floor or ceiling unfilled left.
        for (int r = 0; r < FH_; ++r) {
            for (int c = 0; c < FW_; ++c) {
                if (wall_[local(r, c)] == 1) return fail("a wall was left without a theme");
                if (floor_[local(r, c)] == 0xffff || ceiling_[local(r, c)] == 0xffff) return fail("a floor or ceiling was left unfilled");
            }
        }
        return true;
    }

    int startRow = 0, startCol = 0, startAngle = 0;
    std::string error;

private:
    int rand() { return e_.cRand(); }
    size_t local(int r, int c) const { return size_t(r) * size_t(FW_) + size_t(c); }
    bool inside(int r, int c) const { return r >= 0 && c >= 0 && r < FH_ && c < FW_; }
    // A local wall word; outside the map, a wall (no open cell lies near enough to the edge to read past it).
    uint32_t wallAt(int r, int c) const { return inside(r, c) ? wall_[local(r, c)] : kWall; }
    bool isWall(int r, int c) const { return (wallAt(r, c) & kWall) != 0; }
    bool isOpen(int r, int c) const { return wallAt(r, c) == 0; }
    bool fail(const std::string& why) {
        error = why;
        return false;
    }
    // The lower light nibbles less 2 (none below 0), the quadrant nibble kept, the other bits cleared.
    static uint16_t lessTwo(uint16_t v, bool top, bool middle, bool bottom) {
        const auto less = [](int n) { return n - 2 > 0 ? n - 2 : 0; };
        uint16_t out = uint16_t(v & 0xf000);
        if (top) out = uint16_t(out | (less((v >> 8) & 0xf) << 8));
        if (middle) out = uint16_t(out | (less((v >> 4) & 0xf) << 4));
        if (bottom) out = uint16_t(out | less(v & 0xf));
        return out;
    }
    uint16_t& cell(int r, int c) { return mazeCells_[size_t(r) * size_t(W_) + size_t(c)]; }
    uint8_t& halfAt(int r, int c) { return half_[size_t(r) * size_t(hw_) + size_t(c)]; }

    // 4. The carve: from cell (0, 0), a neighbor still walled on all four sides picked at random (gathered in the order
    // row - 1, row + 1, column - 1, column + 1), the wall between cleared, the cell left pushed; none left, back.
    void carve() {
        int curC = 0, curR = 0;
        int visited = 1;
        std::vector<std::pair<int, int>> stack;
        while (visited < W_ * H_) {
            std::array<int, 4> dirs{};
            int count = 0;
            if (curR - 1 >= 0 && (cell(curR - 1, curC) & 0xf) == 0xf) dirs[size_t(count++)] = 2;
            if (curR + 1 <= H_ - 1 && (cell(curR + 1, curC) & 0xf) == 0xf) dirs[size_t(count++)] = 3;
            if (curC - 1 >= 0 && (cell(curR, curC - 1) & 0xf) == 0xf) dirs[size_t(count++)] = 0;
            if (curC + 1 <= W_ - 1 && (cell(curR, curC + 1) & 0xf) == 0xf) dirs[size_t(count++)] = 1;
            if (count > 0) {
                const int d = dirs[size_t(rand() % count)];
                int nc = curC, nr = curR;
                if (d == 0) {
                    cell(curR, curC) &= uint16_t(~8u);
                    nc = curC - 1;
                    cell(nr, nc) &= uint16_t(~4u);
                } else if (d == 1) {
                    cell(curR, curC) &= uint16_t(~4u);
                    nc = curC + 1;
                    cell(nr, nc) &= uint16_t(~8u);
                } else if (d == 2) {
                    cell(curR, curC) &= uint16_t(~2u);
                    nr = curR - 1;
                    cell(nr, nc) &= uint16_t(~1u);
                } else {
                    cell(curR, curC) &= uint16_t(~1u);
                    nr = curR + 1;
                    cell(nr, nc) &= uint16_t(~2u);
                }
                stack.emplace_back(curC, curR);
                curC = nc;
                curR = nr;
                ++visited;
            } else {
                if (stack.empty()) break;
                curC = stack.back().first;
                curR = stack.back().second;
                stack.pop_back();
            }
        }
    }

    // 5. The half walls: the outer rows and columns walled; each cell's place marked exit (the last cell) or start (the
    // first), its wall toward column + 1 and toward row + 1 kept, and the corner always walled.
    void halfWalls() {
        for (int c = 0; c < hw_; ++c) halfAt(0, c) = halfAt(hh_ - 1, c) = 1;
        for (int r = 0; r < hh_; ++r) halfAt(r, 0) = halfAt(r, hw_ - 1) = 1;
        for (int r = 0; r < H_; ++r) {
            for (int c = 0; c < W_; ++c) {
                if (r == H_ - 1 && c == W_ - 1) halfAt(2 * r + 1, 2 * c + 1) |= 2;
                if (r == 0 && c == 0) halfAt(2 * r + 1, 2 * c + 1) |= 4;
                if (cell(r, c) & 4) halfAt(2 * r + 1, 2 * c + 2) |= 1;
                if (cell(r, c) & 1) halfAt(2 * r + 2, 2 * c + 1) |= 1;
                halfAt(2 * r + 2, 2 * c + 2) |= 1;
            }
        }
    }

    // 6. Each half cell a 2 x 2 block of the full map: the exit's info 1, the start's place, a wall's value 1.
    void fullMaps() {
        for (int R = 0; R < hh_; ++R) {
            for (int C = 0; C < hw_; ++C) {
                const uint8_t h = halfAt(R, C);
                for (int dr = 0; dr < 2; ++dr) {
                    for (int dc = 0; dc < 2; ++dc) {
                        if (h & 2) info_[local(2 * R + dr, 2 * C + dc)] = 1;
                        if (h & 1) wall_[local(2 * R + dr, 2 * C + dc)] = 1;
                    }
                }
                if (h & 4) {
                    startRow = 2 * R;
                    startCol = 2 * C;
                }
            }
        }
    }

    int count(int16_t density) const { return ftol(float(density) * k_); }

    // 9. One quadrant's theme (WriteTheme).
    bool writeTheme(int row0, int col0, int q) {
        if (themeCount_ <= 0) return fail("no theme");
        const int t = rand() % themeCount_;
        lastTheme_ = t;
        const RaycastTheme& th = themes_[size_t(t)];
        if (th.lighting < 0 || th.lighting > 7) return fail("a theme's lighting is out of range");
        const uint8_t* light = kLighting[th.lighting];
        std::vector<uint32_t> walls;
        for (int32_t id : th.walls) {
            if (id != -1) walls.push_back((uint32_t(id) & 0xffffff) | kWall);
        }
        std::vector<uint16_t> floors, ceilings;
        for (int16_t id : th.floors) {
            if (id != -1) floors.push_back(uint16_t(id));
        }
        for (int16_t id : th.ceilings) {
            if (id != -1) ceilings.push_back(uint16_t(id));
        }
        if (walls.empty() || floors.empty() || ceilings.empty()) return fail("a theme lists no walls, floors or ceilings");
        const uint16_t wallLight = uint16_t((q << 12) | (light[2] << 8) | (light[3] << 4) | light[4]);
        const std::array<std::pair<int, int>, 4> blocks{{{row0, col0}, {row0, col0 + bc_}, {row0 + br_, col0}, {row0 + br_, col0 + bc_}}};
        for (const auto& b : blocks) {
            const uint32_t w = walls[size_t(rand() % int(walls.size()))];
            for (int r = b.first; r < std::min(b.first + br_, FH_); ++r) {
                for (int c = b.second; c < std::min(b.second + bc_, FW_); ++c) {
                    if (wall_[local(r, c)] != 1) continue;
                    wall_[local(r, c)] = w;
                    wallLight_[local(r, c)] = wallLight;
                }
            }
        }
        const uint16_t f = floors[size_t(rand() % int(floors.size()))];
        const uint16_t c = ceilings[size_t(rand() % int(ceilings.size()))];
        const uint16_t fcLight = uint16_t((q << 12) | (light[0] << 4) | light[1]);
        for (int r = row0; r < row0 + qr_; ++r) {
            for (int cc = col0; cc < col0 + qc_; ++cc) {
                if (!inside(r, cc)) continue;  // (a quadrant is exactly half the map: never outside)
                floor_[local(r, cc)] = f;
                ceiling_[local(r, cc)] = c;
                fcLight_[local(r, cc)] = fcLight;
            }
        }
        if (th.transparentDensity > 0 && !placeTransparent(th, row0, col0)) return false;
        if (th.objectDensity > 0 && !placeObjects(th, row0, col0)) return false;
        if (th.doorDensity > 0 && !placeDoors(th, row0, col0)) return false;
        if (th.lightSwitch != 0) placeSwitch(row0, col0, q);
        return true;
    }

    // The placement's tries (the rule shared by every kind): as many as the map has cells; each draws a row, then a
    // column, of the quadrant, and runs the kind's tests.
    template <typename Test>
    bool tryPlaces(int row0, int col0, int& r, int& c, Test test) {
        bool found = false;
        int tries = cells_;
        while (true) {
            if (found) break;
            --tries;
            if (tries <= 0) break;
            r = rand() % qr_ + row0;
            c = rand() % qc_ + col0;
            found = test(r, c);
        }
        return found;
    }

    // Transparent walls (pairs of see-through segments across a passage end).
    bool placeTransparent(const RaycastTheme& th, int row0, int col0) {
        std::vector<uint32_t> ids;
        for (int32_t id : th.transparent) {
            if (id != -1) ids.push_back(uint32_t(id) & 0xffffff);
        }
        if (ids.empty()) return fail("a theme lists no transparent walls");
        const int n = count(th.transparentDensity);
        for (int i = 0; i < n; ++i) {
            const int o = rand() % 2;
            int r = 0, c = 0, pr = 0, pc = 0;
            const bool found = tryPlaces(row0, col0, r, c, [&](int rr, int cc) {
                if (!isWall(rr, cc) || !(3 < rr && rr < FH_ - 4 && 3 < cc && cc < FW_ - 4)) return false;
                if (o == 0) {
                    if (isWall(rr - 1, cc) && isOpen(rr - 2, cc) && isOpen(rr + 1, cc)) {
                        pr = rr - 1;
                        pc = cc;
                        return isWall(rr, cc - 1) && isWall(rr, cc + 1) && isWall(rr - 1, cc - 1) && isWall(rr - 1, cc + 1);
                    }
                    if (isWall(rr + 1, cc) && isOpen(rr + 2, cc) && isOpen(rr - 1, cc)) {
                        pr = rr + 1;
                        pc = cc;
                        return isWall(rr, cc - 1) && isWall(rr, cc + 1) && isWall(rr + 1, cc - 1) && isWall(rr + 1, cc + 1);
                    }
                    return false;
                }
                if (isWall(rr, cc - 1) && isOpen(rr, cc - 2) && isOpen(rr, cc + 1)) {
                    pr = rr;
                    pc = cc - 1;
                    return isWall(rr - 1, cc) && isWall(rr + 1, cc) && isWall(rr - 1, cc - 1) && isWall(rr + 1, cc - 1);
                }
                if (isWall(rr, cc + 1) && isOpen(rr, cc + 2) && isOpen(rr, cc - 1)) {
                    pr = rr;
                    pc = cc + 1;
                    return isWall(rr - 1, cc) && isWall(rr + 1, cc) && isWall(rr - 1, cc + 1) && isWall(rr + 1, cc + 1);
                }
                return false;
            });
            if (!found) break;
            const uint32_t v = ids[size_t(rand() % int(ids.size()))] | kSeeThrough | kMasked | (o ? kRecessHorizontal : kRecessVertical);
            wall_[local(r, c)] = v;
            wall_[local(pr, pc)] = v;
        }
        return true;
    }

    // Object walls (a lower wall standing at a passage's end, drawn half a cell in).
    bool placeObjects(const RaycastTheme& th, int row0, int col0) {
        std::vector<std::pair<uint32_t, int16_t>> ids;
        for (size_t i = 0; i < 10; ++i) {
            if (th.objects[i] == -1) continue;
            if (th.objectHeights[i] == -1) return fail("an object wall has no height");
            ids.emplace_back(uint32_t(th.objects[i]), th.objectHeights[i]);
        }
        if (ids.empty()) return fail("a theme lists no object walls");
        const int n = count(th.objectDensity);
        const int full = 128 * wallH_;
        for (int i = 0; i < n; ++i) {
            const int o = rand() % 2;
            int r = 0, c = 0;
            const bool found = tryPlaces(row0, col0, r, c, [&](int rr, int cc) {
                if (!isWall(rr, cc) || !(1 <= rr && rr <= FH_ - 2 && 1 <= cc && cc <= FW_ - 2)) return false;
                if (o == 0) {
                    if (isWall(rr - 1, cc) && isWall(rr, cc - 1) && isWall(rr, cc + 1) && isWall(rr - 1, cc - 1) && isWall(rr - 1, cc + 1) &&
                        isOpen(rr + 1, cc))
                        return true;
                    return isWall(rr + 1, cc) && isWall(rr, cc - 1) && isWall(rr, cc + 1) && isWall(rr + 1, cc - 1) && isWall(rr + 1, cc + 1) &&
                           isOpen(rr - 1, cc);
                }
                if (isWall(rr, cc - 1) && isWall(rr - 1, cc) && isWall(rr + 1, cc) && isWall(rr - 1, cc - 1) && isWall(rr + 1, cc - 1) &&
                    isOpen(rr, cc + 1))
                    return true;
                return isWall(rr, cc + 1) && isWall(rr - 1, cc) && isWall(rr + 1, cc) && isWall(rr - 1, cc + 1) && isWall(rr + 1, cc + 1) &&
                       isOpen(rr, cc - 1);
            });
            if (!found) break;
            const auto& pick = ids[size_t(rand() % int(ids.size()))];
            const int h = std::min<int>(pick.second, full - 1);
            const uint32_t b0 = pick.first & 0xff, b1 = (pick.first >> 8) & 0xff, b2 = (pick.first >> 16) & 0xff;
            uint32_t v = pick.first & 0xffffff;
            if (b0 == 0 || (b1 == 0 && h > 128) || (b2 == 0 && h > 256)) v |= kSeeThrough;
            v |= kMasked | (o ? kRecessHorizontal : kRecessVertical);
            wall_[local(r, c)] = v;
            height_[local(r, c)] = uint16_t(h);
            wallLight_[local(r, c)] = lessTwo(wallLight_[local(r, c)], true, true, true);
            fcLight_[local(r, c)] = lessTwo(fcLight_[local(r, c)], false, true, true);
        }
        return true;
    }

    // Doors (an open cell of a passage, next to a wall end, its wall drawn half a cell in, the light of the walls
    // beside it carried over).
    bool placeDoors(const RaycastTheme& th, int row0, int col0) {
        std::vector<uint32_t> ids;
        for (int32_t id : th.doors) {
            if (id != -1) ids.push_back(uint32_t(id) & 0xffffff);
        }
        if (ids.empty()) return fail("a theme lists no doors");
        const int n = count(th.doorDensity);
        for (int i = 0; i < n; ++i) {
            const int o = rand() % 2;
            const int s = rand() % 2;
            int r = 0, c = 0, pr = 0, pc = 0;
            const auto infoFree = [&](int rr, int cc) {
                return info_[local(rr, cc)] == 0 && info_[local(pr, pc)] == 0 && !(rr == startRow && cc == startCol) &&
                       !(pr == startRow && pc == startCol);
            };
            const bool found = tryPlaces(row0, col0, r, c, [&](int rr, int cc) {
                if (!isOpen(rr, cc)) return false;
                if (o == 0) {
                    if (isOpen(rr, cc - 1) && isWall(rr, cc + 1) && isWall(rr, cc - 2) && isOpen(rr - 1, cc) && isOpen(rr - 2, cc) &&
                        isOpen(rr + 1, cc) && isOpen(rr + 2, cc) && isOpen(rr - 1, cc - 1) && isOpen(rr - 2, cc - 1) && isOpen(rr + 1, cc - 1) &&
                        isOpen(rr + 2, cc - 1)) {
                        pr = rr;
                        pc = cc - 1;
                        return infoFree(rr, cc);
                    }
                    if (isOpen(rr, cc + 1) && isWall(rr, cc - 1) && isWall(rr, cc + 2) && isOpen(rr - 1, cc) && isOpen(rr - 2, cc) &&
                        isOpen(rr + 1, cc) && isOpen(rr + 2, cc) && isOpen(rr - 1, cc + 1) && isOpen(rr - 2, cc + 1) && isOpen(rr + 1, cc + 1) &&
                        isOpen(rr + 2, cc + 1)) {
                        pr = rr;
                        pc = cc + 1;
                        return infoFree(rr, cc);
                    }
                    return false;
                }
                if (isOpen(rr - 1, cc) && isWall(rr + 1, cc) && isWall(rr - 2, cc) && isOpen(rr, cc - 1) && isOpen(rr, cc - 2) &&
                    isOpen(rr, cc + 1) && isOpen(rr, cc + 2) && isOpen(rr - 1, cc - 1) && isOpen(rr - 1, cc - 2) && isOpen(rr - 1, cc + 1) &&
                    isOpen(rr - 1, cc + 2)) {
                    pr = rr - 1;
                    pc = cc;
                    return infoFree(rr, cc);
                }
                if (isOpen(rr + 1, cc) && isWall(rr - 1, cc) && isWall(rr + 2, cc) && isOpen(rr, cc - 1) && isOpen(rr, cc - 2) &&
                    isOpen(rr, cc + 1) && isOpen(rr, cc + 2) && isOpen(rr + 1, cc - 1) && isOpen(rr + 1, cc - 2) && isOpen(rr + 1, cc + 1) &&
                    isOpen(rr + 1, cc + 2)) {
                    pr = rr + 1;
                    pc = cc;
                    return infoFree(rr, cc);
                }
                return false;
            });
            if (!found) break;
            const uint32_t v = ids[size_t(rand() % int(ids.size()))] | 0x38000000u;
            int dr = r, dc = c;
            if (o == 0) {
                if (s == 0) {
                    dc = std::max(c, pc);
                    wall_[local(r, dc)] = v | kRecessVertical;
                    wall_[local(r, dc - 1)] = wall_[local(r, dc - 2)];
                    wallLight_[local(r, dc)] = wallLight_[local(r, dc + 1)];
                    wallLight_[local(r, dc - 1)] = wallLight_[local(r, dc - 2)];
                } else {
                    dc = std::min(c, pc);
                    wall_[local(r, dc)] = v | kRecessVertical;
                    wall_[local(r, dc + 1)] = wall_[local(r, dc + 2)];
                    wallLight_[local(r, dc)] = wallLight_[local(r, dc - 1)];
                    wallLight_[local(r, dc + 1)] = wallLight_[local(r, dc + 2)];
                }
            } else {
                if (s == 0) {
                    dr = std::min(r, pr);
                    wall_[local(dr, c)] = v | kRecessHorizontal;
                    wall_[local(dr + 1, c)] = wall_[local(dr + 2, c)];
                    wallLight_[local(dr, c)] = wallLight_[local(dr - 1, c)];
                    wallLight_[local(dr + 1, c)] = wallLight_[local(dr + 2, c)];
                } else {
                    dr = std::max(r, pr);
                    wall_[local(dr, c)] = v | kRecessHorizontal;
                    wall_[local(dr - 1, c)] = wall_[local(dr - 2, c)];
                    wallLight_[local(dr, c)] = wallLight_[local(dr + 1, c)];
                    wallLight_[local(dr - 1, c)] = wallLight_[local(dr - 2, c)];
                }
            }
            wallLight_[local(dr, dc)] = lessTwo(wallLight_[local(dr, dc)], true, true, true);
            fcLight_[local(dr, dc)] = lessTwo(fcLight_[local(dr, dc)], false, true, true);
        }
        return true;
    }

    // The light switch: an open cell with no info, not the start; its floor the RCLB's switch floor.
    void placeSwitch(int row0, int col0, int q) {
        int r = 0, c = 0;
        const bool found = tryPlaces(row0, col0, r, c, [&](int rr, int cc) {
            return wall_[local(rr, cc)] == 0 && info_[local(rr, cc)] == 0 && !(rr == startRow && cc == startCol);
        });
        if (!found) return;
        info_[local(r, c)] = uint32_t(q << 8) | 2u;
        fcLight_[local(r, c)] = lessTwo(fcLight_[local(r, c)], false, true, true);
        floor_[local(r, c)] = switchFloor_;
    }

    // The exit floor: the fourth quadrant's theme, one pick; the four exit cells in row-major order its ids e to e + 3.
    bool exitFloor() {
        const RaycastTheme& th = themes_[size_t(lastTheme_)];
        std::vector<uint16_t> ids;
        for (int16_t id : th.exitFloors) {
            if (id != -1) ids.push_back(uint16_t(id));
        }
        if (ids.empty()) return fail("a theme lists no exit floors");
        const uint16_t e = ids[size_t(rand() % int(ids.size()))];
        uint16_t i = 0;
        for (int r = 0; r < FH_; ++r) {
            for (int c = 0; c < FW_; ++c) {
                if (info_[local(r, c)] != 1) continue;
                floor_[local(r, c)] = uint16_t(e + i++);
                fcLight_[local(r, c)] = lessTwo(fcLight_[local(r, c)], false, true, true);
            }
        }
        return true;
    }

    // 10. The start angle, toward the first open way of two cells: east, north, west, south; else 512.
    void startAngleFromMap() {
        const int sr = startRow, sc = startCol;
        if (wallAt(sr, sc + 1) == 0 && wallAt(sr, sc + 2) == 0) startAngle = 0;
        else if (wallAt(sr - 1, sc) == 0 && wallAt(sr - 2, sc) == 0) startAngle = 1024;
        else if (wallAt(sr, sc - 1) == 0 && wallAt(sr, sc - 2) == 0) startAngle = 2048;
        else if (wallAt(sr + 1, sc) == 0 && wallAt(sr + 2, sc) == 0) startAngle = 3072;
        else startAngle = 512;
    }

    Engine& e_;
    const std::vector<RaycastTheme>& themes_;
    uint16_t switchFloor_ = 0;
    int W_ = 0, H_ = 0, wallH_ = 3, hw_ = 0, hh_ = 0, FW_ = 0, FH_ = 0, cells_ = 0;
    float k_ = 0;
    int themeCount_ = 0, lastTheme_ = 0;
    int qc_ = 2, qr_ = 2, bc_ = 1, br_ = 1;
    std::vector<uint16_t> mazeCells_;
    std::vector<uint8_t> half_;
    std::vector<uint32_t> wall_, info_;
    std::vector<uint16_t> floor_, ceiling_, wallLight_, fcLight_, height_;
};

// The sine and cosine tables, 4096 to the turn (float, from double math).
const std::array<float, 4096>& sineTable() {
    static const std::array<float, 4096> table = [] {
        std::array<float, 4096> t{};
        for (size_t i = 0; i < t.size(); ++i) t[i] = float(std::sin(double(i) * 3.14159265358979323846 * 2.0 / 4096.0));
        return t;
    }();
    return table;
}
const std::array<float, 4096>& cosineTable() {
    static const std::array<float, 4096> table = [] {
        std::array<float, 4096> t{};
        for (size_t i = 0; i < t.size(); ++i) t[i] = float(std::cos(double(i) * 3.14159265358979323846 * 2.0 / 4096.0));
        return t;
    }();
    return table;
}

// A texture with its 8 shade levels in the 16-bit form (level 0 the texture itself).
struct RaycastTexture {
    int32_t width = 0, height = 0;
    std::array<std::vector<uint16_t>, 8> levels;
    bool loaded() const { return width > 0 && height > 0; }
    uint16_t at(int level, int32_t row, int32_t column) const {
        if (row < 0 || column < 0 || row >= height || column >= width) return kKey565;
        return levels[size_t(std::clamp(level, 0, 7))][size_t(row) * size_t(width) + size_t(column)];
    }
};

// Light sourcing: per field of the 16-bit pixel (5, 6 and 5 bits), an accumulator in 16.16 that
// loses an eighth of the field at each level; the key color untouched at every level; below zero (above the field's
// mask) taken as 0.
void shadeLevels(RaycastTexture& t) {
    const std::vector<uint16_t>& base = t.levels[0];
    for (size_t l = 1; l < 8; ++l) t.levels[l].resize(base.size());
    static constexpr int kShift[3] = {11, 5, 0};
    static constexpr uint32_t kMask[3] = {31, 63, 31};
    for (size_t i = 0; i < base.size(); ++i) {
        const uint16_t p = base[i];
        int32_t acc[3], step[3];
        for (int f = 0; f < 3; ++f) {
            const uint32_t field = (uint32_t(p) >> kShift[f]) & kMask[f];
            acc[f] = int32_t(field << 16);
            step[f] = ftol(float(field) / 8.0f * 65536.0f);
        }
        for (size_t l = 1; l < 8; ++l) {
            if (p == kKey565) {
                t.levels[l][i] = p;
                continue;
            }
            uint32_t out = 0;
            for (int f = 0; f < 3; ++f) {
                acc[f] -= step[f];
                uint32_t v = (uint32_t(acc[f]) >> 16) & 0xffff;
                if (v > kMask[f]) v = 0;
                out |= v << kShift[f];
            }
            t.levels[l][i] = uint16_t(out);
        }
    }
}

// The 16-bit form of a picture's pixel and back (Krolmeister's 5-6-5, as TangramPuzzle::brightened).
uint16_t to565(uint32_t p) { return uint16_t((((p & 0xff) >> 3) << 11) | ((((p >> 8) & 0xff) >> 2) << 5) | (((p >> 16) & 0xff) >> 3)); }
uint32_t from565(uint16_t w) { return rgb(uint32_t((w >> 11) & 31) << 3, uint32_t((w >> 5) & 63) << 2, uint32_t(w & 31) << 3); }

class RaycastPuzzle : public Puzzle {
public:
    void read(In& in) override {
        width_ = in.u16();
        height_ = in.u16();
        wallH_ = in.u8();
        switchSound_ = in.name(33);
        switchChannel_ = in.u16();
        pusherSound_ = in.name(33);
        pusherChannel_ = in.u16();
        slot_.readNormal(in);
        solved_.read(in);
        solveSound_.readNormal(in);
    }
    // The keys, taken while the maze runs, the game is being played and no conversation runs: the
    // arrows (on going down, both of the arrow's marks cleared and then its fast one set with Ctrl held, else its plain
    // one; on going up both cleared), R and M, and with the developers' switch on (Ctrl+Shift+Tab) Page Up, Page Down
    // and Home. Each mark is acted on by the next frame's step.
    // (In games 3 and 6: from the maze's set-up to its end the main loop leaves the view's turning step out.)
    bool holdsView() const override { return running_; }
    bool windowsKey(Engine& e, int code, bool down) override {
        if (state != State::Run || !running_ || e.conversationBusy(nullptr)) return false;
        // (Going down, the arrows also want the original's movement setting, as in games 3 and 6
        // (Engine::movementSettingOn); going up they are cleared whatever it is.)
        const int arrow = code == 37 ? kLeft : code == 39 ? kRight : code == 38 ? kForward : code == 40 ? kBack : -1;
        if (arrow >= 0) {
            if (down && !e.movementSettingOn()) return false;
            plain_[size_t(arrow)] = fast_[size_t(arrow)] = false;
            if (down) (e.controlKeyHeld() ? fast_ : plain_)[size_t(arrow)] = true;
            return true;
        }
        if (!down) return false;
        if (code == 'R') {
            keyR_ = true;
            return true;
        }
        if (code == 'M') {
            keyM_ = true;
            return true;
        }
        if (!e.developerMode()) return false;
        if (code == 33) keyPgUp_ = true;
        else if (code == 34) keyPgDn_ = true;
        else if (code == 36) keyHome_ = true;
        else return false;
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            // (In games 3 and 6, the mark is the game's flag 1000: with it 0, the call only sets it and the set-up is
            // the next frame's; with it already set, the set-up is at once. The maze never clears it.)
            if (e.flagValue(1000) == 0) {
                e.setFlag(1000, 1);
                return;
            }
            if (!begin(e)) {
                finish();
                return;
            }
            state = State::Run;
        }
        if (state == State::Run) {
            run(e);
            if (state != State::Run) return;
            // (The per-frame render entry: the step, then DrawMaze.)
            step(e);
            drawMaze();
            show(e);
        }
    }

private:
    enum : int { kLeft = 0, kRight = 1, kForward = 2, kBack = 3 };
    static constexpr int kViewCount = 6;
    static constexpr int kZWidth = 536, kZHeight = 292;
    static constexpr int kBands = 21248;

    struct Switch {
        int id = 0;
        bool on = false, armed = true;
        int row = 0, col = 0;
    };

    // ── set-up ──
    bool begin(Engine& e) {
        const Bytes& view = e.boot().raycastView;
        const Bytes& rclb = e.boot().raycastThemes;
        if (width_ < 5 || width_ > 40 || height_ < 5 || height_ > 40) return broken(e, "the maze's size is out of range");
        std::vector<RaycastTheme> themes(10);
        for (size_t i = 0; i < themes.size(); ++i) {
            const size_t o = 4 + i * 350;
            RaycastTheme& t = themes[i];
            t.name = bytesText(rclb, o, 100);
            for (size_t k = 0; k < 10; ++k) {
                t.walls[k] = int32_t(bytesU32(rclb, o + 0x64 + 4 * k));
                t.floors[k] = int16_t(bytesU16(rclb, o + 0x8c + 2 * k));
                t.exitFloors[k] = int16_t(bytesU16(rclb, o + 0xa0 + 2 * k));
                t.ceilings[k] = int16_t(bytesU16(rclb, o + 0xb4 + 2 * k));
                t.doors[k] = int32_t(bytesU32(rclb, o + 0xc8 + 4 * k));
                t.transparent[k] = int32_t(bytesU32(rclb, o + 0xf0 + 4 * k));
                t.objects[k] = int32_t(bytesU32(rclb, o + 0x118 + 4 * k));
                t.objectHeights[k] = int16_t(bytesU16(rclb, o + 0x140 + 2 * k));
            }
            t.lighting = int16_t(bytesU16(rclb, o + 0x154));
            t.lightSwitch = int16_t(bytesU16(rclb, o + 0x156));
            t.transparentDensity = int16_t(bytesU16(rclb, o + 0x158));
            t.objectDensity = int16_t(bytesU16(rclb, o + 0x15a));
            t.doorDensity = int16_t(bytesU16(rclb, o + 0x15c));
        }
        RaycastBuilder builder(e, themes, bytesU16(rclb, 0));
        if (!builder.generate(width_, height_, wallH_, maps_)) return broken(e, builder.error);
        // (The builder's last writes: the wall height and the eye factor 5.5, reset at every build.)
        factor_ = 5.5f;
        wallTop_ = int32_t(wallH_) * 128;
        altMax_ = float((wallTop_ - 16) / 16);
        eye_ = ftol(factor_ * 16.0f);
        if (!validateMap(e)) return false;
        if (!loadTextures(e, view)) return false;
        glideSteps_ = 0;
        accR_ = accC_ = stepR_ = stepC_ = dR_ = dC_ = 0;
        glideNext_ = 0;
        row_ = builder.startRow * 128 + 64;
        col_ = builder.startCol * 128 + 64;
        angle_ = builder.startAngle;
        viewIndex_ = std::clamp<int>(bytesU16(view, 0x60), 0, kViewCount - 1);
        viewDir_ = 1;
        setView(view);
        columnAngles();
        bands_.assign(kBands, 7);
        size_t at = 0;
        for (int level = 0; level < 8 && at < bands_.size(); ++level) {
            const int n = ftol(128.0 * (6 + level));
            for (int k = 0; k < n && at < bands_.size(); ++k) bands_[at++] = uint8_t(level);
        }
        zbuf_.assign(size_t(kZWidth) * kZHeight, 0);
        zMark_ = 0;
        // (The pointer: the last place taken as where it is, not in the view; then it is put at a quarter
        // of the frame's width, half its height.)
        int32_t px = 0, py = 0;
        e.pointerInViewport(px, py);
        prevX_ = px;
        prevY_ = py;
        inView_ = false;
        // (The pointer's watch, see watchPointer: its last place taken as where it is, its pause off, as the full
        // redraw at the set-up's end leaves it.)
        // (In game 3: the step's last place is where it last looked in play, which while the scene is entered by a
        // click is the place the pointer rests at, and the pointer's place now. The jump goes to the frame's width less
        // one over 4 and its height less one over 2, on the screen, the frame's own corner not added; the jump also
        // puts the pointer's picture there, the rectangle the step's first look tests.)
        watchX_ = px;
        watchY_ = py;
        watchPause_ = false;
        // (The jump is of the system's pointer, the shape's corner: the hot spot lands the shape's hot spot beyond.)
        int32_t shapeW = 0, shapeH = 0, hotX = 0, hotY = 0;
        if (e.pointerAtShapeCorner()) e.shownPointerShape(shapeW, shapeH, hotX, hotY);
        const int32_t jumpX = (e.boot().viewport.width() - 1) / 4 + hotX, jumpY = (e.boot().viewport.height() - 1) / 2 + hotY;
        jumpX_ = jumpX - e.boot().viewport.left;
        jumpY_ = jumpY - e.boot().viewport.top;
        watchRectFromJump_ = true;
        e.askPointerJump(jumpX, jumpY);
        // (The map: its colors from RCPR, 8-bit made 5- and 6-bit by the display's fields once a run (here each time,
        // the same); hidden.)
        for (size_t i = 0; i < 10; ++i) {
            const size_t o = 0x62 + 3 * i;
            mapColors_[i] = from565(uint16_t(((bytesU8(view, o) >> 3) << 11) | ((bytesU8(view, o + 1) >> 2) << 5) | (bytesU8(view, o + 2) >> 3)));
        }
        buildMap();
        mapState_ = 0;
        mapShown_ = false;
        keyM_ = false;
        plain_.fill(false);
        fast_.fill(false);
        keyR_ = keyPgUp_ = keyPgDn_ = keyHome_ = false;
        ghost_ = false;
        pushed_ = false;
        running_ = true;
        step(e);
        // (In games 3 and 6: the set-up's end sets the game's flag 1001.)
        e.setFlag(1001, 1);
        exitStage_ = 0;
        return true;
    }

    bool broken(Engine& e, const std::string& why) {
        // (In game 3: each of these errors puts up the original's message box and ends the game; game 3's data reaches
        // none of them. Here the game ends with the reason logged, the box not shown.)
        e.endProgram("raycast maze: " + why);
        return false;
    }

    // ValidateMap and the textures' marking (4.2 steps 5 and 6).
    bool validateMap(Engine& e) {
        exits_.clear();
        switches_.clear();
        const int side = RaycastMaps::kSide;
        for (int r = 0; r < side; ++r) {
            for (int c = 0; c < side; ++c) {
                const size_t i = RaycastMaps::at(r, c);
                const int h = maps_.height[i];
                if (h < eye_ || h > wallTop_) return broken(e, "a height is outside the eye and the wall's top");
                const uint32_t w = maps_.wall[i];
                if ((w & kDoor) && !(w & (kRecessVertical | kRecessHorizontal))) return broken(e, "a door is not recessed");
                const uint32_t kind = maps_.info[i] & 0xff;
                if (kind == 1) {
                    if (exits_.size() >= 4) return broken(e, "more than four exits");
                    exits_.emplace_back(r, c);
                } else if (kind == 2) {
                    Switch s;
                    s.id = int((maps_.info[i] >> 8) & 0xff);
                    if (s.id < 1 || s.id > 15) return broken(e, "a switch's number is out of range");
                    s.row = r;
                    s.col = c;
                    switches_.push_back(s);
                }
            }
        }
        if (exits_.empty()) return broken(e, "no exit");
        return true;
    }

    bool loadTextures(Engine& e, const Bytes& view) {
        walls_.assign(85, {});
        specials_.assign(40, {});
        floors_.assign(85, {});
        ceilings_.assign(25, {});
        std::vector<bool> wallUsed(85), specialUsed(40), floorUsed(85), ceilingUsed(25);
        const auto mark = [](std::vector<bool>& used, uint32_t n) {
            if (n < used.size()) used[n] = true;
        };
        for (size_t i = 0; i < maps_.wall.size(); ++i) {
            const uint32_t w = maps_.wall[i];
            if (w != 0) {
                for (int b = 0; b < 3; ++b) {
                    const uint32_t byte = (w >> (8 * b)) & 0xff;
                    if (byte == 0) continue;
                    if (byte & 0x80) mark(specialUsed, byte & 0x7f);
                    else mark(wallUsed, byte);
                }
                if (!(w & kSeeThrough)) {
                    const int h = maps_.height[i];
                    if (((w & 0xff) == 0 && h > 0) || (((w >> 8) & 0xff) == 0 && h > 128) || (((w >> 16) & 0xff) == 0 && h > 256))
                        return broken(e, "a wall shows a segment with no texture");
                }
            }
            mark(floorUsed, maps_.floor[i]);
            mark(ceilingUsed, maps_.ceiling[i]);
        }
        // (The names: 235 slots of 33 bytes, each upper-cased and classed by the one of WALL, SPW, CEIL and FLOOR it
        // holds; walls and special walls numbered from 1, floors and ceilings from 0, in the order met.)
        int nWall = 1, nSpecial = 1, nFloor = 0, nCeiling = 0;
        for (size_t slot = 0; slot < 235; ++slot) {
            const std::string name = bytesText(view, 0x80 + slot * 33, 33);
            if (name.empty()) continue;
            std::string upper = name;
            for (char& ch : upper) ch = char(std::toupper(static_cast<unsigned char>(ch)));
            const bool isWall = upper.find("WALL") != std::string::npos, isSpecial = upper.find("SPW") != std::string::npos;
            const bool isCeiling = upper.find("CEIL") != std::string::npos, isFloor = upper.find("FLOOR") != std::string::npos;
            if (int(isWall) + int(isSpecial) + int(isCeiling) + int(isFloor) != 1) return broken(e, "a texture name is not of one kind");
            std::vector<RaycastTexture>* into = nullptr;
            int number = 0;
            bool used = false;
            if (isWall) {
                number = nWall++;
                into = &walls_;
                used = size_t(number) < wallUsed.size() && wallUsed[size_t(number)];
            } else if (isSpecial) {
                number = nSpecial++;
                into = &specials_;
                used = size_t(number) < specialUsed.size() && specialUsed[size_t(number)];
            } else if (isFloor) {
                number = nFloor++;
                into = &floors_;
                used = size_t(number) < floorUsed.size() && floorUsed[size_t(number)];
            } else {
                number = nCeiling++;
                into = &ceilings_;
                used = size_t(number) < ceilingUsed.size() && ceilingUsed[size_t(number)];
            }
            if (!used || size_t(number) >= into->size()) continue;
            if (!e.resources().has(name)) {
                e.log("raycast maze: texture " + name + " is missing");
                continue;
            }
            const auto picture = e.resources().image(name, false);
            if (!picture) continue;
            RaycastTexture& t = (*into)[size_t(number)];
            t.width = picture->width;
            t.height = picture->height;
            t.levels[0].resize(picture->pixels.size());
            for (size_t p = 0; p < picture->pixels.size(); ++p) t.levels[0][p] = to565(picture->pixels[p]);
            shadeLevels(t);
        }
        return true;
    }

    // ── the view and its tables ──
    void setView(const Bytes& view) {
        const size_t o = size_t(viewIndex_) * 16;
        l_ = int32_t(bytesU32(view, o));
        t_ = int32_t(bytesU32(view, o + 4));
        r_ = int32_t(bytesU32(view, o + 8));
        b_ = int32_t(bytesU32(view, o + 12));
        r_ = std::clamp(r_, 0, kZWidth - 1);
        b_ = std::clamp(b_, 0, kZHeight - 1);
        l_ = std::clamp(l_, 0, r_);
        t_ = std::clamp(t_, 0, b_);
        w_ = r_ - l_;
        h_ = b_ - t_;
        cy_ = t_ + (h_ >> 1);
        cx_ = l_ + (w_ >> 1);
        // (A full redraw, in game 3: the next frame first copies the scene's own picture over the whole view, under the
        // maze; so until the maze draws a pixel again the scene shows there, and after that a pixel the maze leaves
        // undrawn keeps what it last drew. The redraw also takes the pointer's watch off pause.)
        frame_.assign(size_t(w_ + 1) * size_t(h_ + 1), 0);
        drawn_.assign(frame_.size(), 0);
        watchPause_ = false;
    }
    int32_t angleOf(int32_t i) const {
        const double unit = double(float(4096.0 / (2.0 * 3.14159265358979323846)));
        int32_t a = ftol(std::atan(double((float(i) - float(cx_)) / 192.0f)) * unit);
        if (a < 0) a += 4096;
        if (a > 4095) a -= 4096;
        return a;
    }
    void columnAngles() {
        colAngle_.assign(kZWidth, 0);
        for (int32_t i = 0; i < kZWidth; ++i) colAngle_[size_t(i)] = angleOf(i);
        leftAngle_ = angleOf(l_);
        rightAngle_ = angleOf(r_);
    }

    // ── the exit, its sound and the end ──
    void run(Engine& e) {
        if (exitStage_ == 0) {
            const int cr = row_ >> 7, cc = col_ >> 7;
            const bool atExit = std::any_of(exits_.begin(), exits_.end(), [&](const std::pair<int, int>& x) { return x.first == cr && x.second == cc; });
            if (!atExit) return;
            if (!silentName(solveSound_.name)) {
                solveSound_.play(e);
                exitStage_ = 1;
            } else {
                exitStage_ = 2;
            }
            return;
        }
        if (exitStage_ == 1) {
            if (!e.soundPlaying(solveSound_.channel)) {
                e.stopSound(solveSound_.channel);
                exitStage_ = 2;
            }
            return;
        }
        end(e);
    }
    // (Games 3 and 6: the end leaves the text box as it is, so a map shown stays there until words are next written in
    // the box (Engine::keepInTextBox).)
    void end(Engine& e) {
        if (mapShown_ && shownMap_) e.keepInTextBox(shownMap_);
        e.stopSound(switchChannel_);
        e.stopSound(pusherChannel_);
        running_ = false;
        solved_.apply(e);
        finish();
    }

    // ── the per-frame step ──
    void step(Engine& e) {
        if (exitStage_ == 0) move(e);
        switches(e);
        pusherSound(e);
        if (keyR_) {
            viewIndex_ += viewDir_;
            if (viewIndex_ < 0) {
                viewDir_ = 1;
                viewIndex_ = 1;
            } else if (viewIndex_ >= kViewCount) {
                viewDir_ = -1;
                viewIndex_ = 4;
            }
            setView(e.boot().raycastView);
            columnAngles();
            std::fill(zbuf_.begin(), zbuf_.end(), uint8_t(0));
            zMark_ = 0;
            keyR_ = false;
        }
        if (keyM_) {
            keyM_ = false;
            if (mapShown_) {
                mapState_ = 2;
            } else {
                mapState_ = 0;
                mapShown_ = true;
            }
        }
        if (mapShown_) updateMap(e);
        if (keyPgUp_) {
            factor_ += 0.5f;
            if (factor_ > altMax_) factor_ = altMax_;
            eye_ = ftol(factor_ * 16.0f);
            keyPgUp_ = false;
        } else if (keyPgDn_) {
            factor_ -= 0.5f;
            if (factor_ < 1.0f) factor_ = 1.0f;
            eye_ = ftol(factor_ * 16.0f);
            keyPgDn_ = false;
        }
        if (keyHome_) {
            ghost_ = !ghost_;
            keyHome_ = false;
        }
        // (The figures' Angle line, while the maze runs.)
        e.mazeFigures(angle_, ftol(float(angle_) * 0.087890625f), factor_, ghost_);
    }

    uint32_t wallAt(int r, int c) const {
        if (r < 0 || c < 0 || r >= RaycastMaps::kSide || c >= RaycastMaps::kSide) return kBorder;
        return maps_.wall[RaycastMaps::at(r, c)];
    }

    // Whether the pointer is in the view, in game 3: its game input step, each frame before the maze's own, looks at
    // the pointer only when it has moved since the step last looked and the step did not look the frame before (each
    // look pauses the next frame's, but for a look that finds the pointer's picture wholly in the view). It tests the
    // pointer's picture its last look took (or the set-up's jump), the rectangle the pointer's shape covers (the point
    // when no shape is drawn), every edge included, and then takes the picture where the pointer is now: during a
    // conversation the maze's mark is cleared and the last place taken as where the pointer is; wholly inside the frame
    // the mark is whether the picture lies wholly in the view's rect; wholly outside the frame the mark is cleared as
    // in a conversation; across the frame's edge it stays as it was.
    void watchPointer(Engine& e, int32_t px, int32_t py) {
        if ((px == watchX_ && py == watchY_) || watchPause_) {
            watchPause_ = false;
            return;
        }
        watchX_ = px;
        watchY_ = py;
        Rect shape;
        int32_t nowLeft = px, nowTop = py, nowRight = px, nowBottom = py;
        if (e.pointerPictureInView(shape)) {
            nowLeft = shape.left;
            nowTop = shape.top;
            nowRight = shape.right - 1;
            nowBottom = shape.bottom - 1;
        }
        if (watchRectFromJump_) {
            watchRectFromJump_ = false;
            watchLeft_ = nowLeft + jumpX_ - px;
            watchTop_ = nowTop + jumpY_ - py;
            watchRight_ = nowRight + jumpX_ - px;
            watchBottom_ = nowBottom + jumpY_ - py;
        }
        const int32_t left = watchLeft_, top = watchTop_, right = watchRight_, bottom = watchBottom_;
        watchLeft_ = nowLeft;
        watchTop_ = nowTop;
        watchRight_ = nowRight;
        watchBottom_ = nowBottom;
        const int32_t frameRight = e.boot().viewport.width() - 1, frameBottom = e.boot().viewport.height() - 1;
        const auto clear = [&] {
            inView_ = false;
            prevX_ = px;
            prevY_ = py;
            watchPause_ = true;
        };
        if (e.conversationBusy(nullptr)) {
            clear();
        } else if (left >= 0 && top >= 0 && right <= frameRight && bottom <= frameBottom) {
            inView_ = left >= l_ && top >= t_ && right <= r_ && bottom <= b_;
            watchPause_ = !inView_;
        } else if (bottom < 0 || top > frameBottom || right < 0 || left > frameRight) {
            clear();
        } else {
            watchPause_ = true;
        }
    }

    void move(Engine& e) {
        const auto& sine = sineTable();
        const auto& cosine = cosineTable();
        // (The time between steps from the tick count, in microseconds; the first call of the original's run 0. The
        // last tick is the original's, kept from one maze to the next.)
        const uint32_t now = e.totalTimeMs();
        int32_t& started = e.remembered("raycast-ticks-begun");
        int32_t& last = e.remembered("raycast-last-tick");
        if (!started) {
            started = 1;
            last = int32_t(now);
        }
        const uint32_t elapsed = (now - uint32_t(last)) * 1000u;
        last = int32_t(now);
        int32_t px = 0, py = 0;
        e.pointerInViewport(px, py);
        watchPointer(e, px, py);
        const bool leftButton = e.pointerPressed(), rightButton = e.rightPressed();
        if (inView_ && (leftButton || rightButton)) {
            if (px < prevX_) {
                angle_ -= ftol(float(prevX_ - px) * 5.0f);
                if (angle_ < 0) angle_ += 4096;
            }
            if (px > prevX_) {
                angle_ += ftol(float(px - prevX_) * 5.0f);
                if (angle_ > 4095) angle_ -= 4096;
            }
        }
        prevX_ = px;
        prevY_ = py;
        const float turn = float(double(elapsed)) * 0.0006f;
        const float stepSize = float(double(elapsed)) * 0.0002f;
        // (One turn a frame, in this order: the plain right, the plain left, the fast right, the fast left.)
        if (plain_[kRight]) {
            angle_ = ftol(float(angle_) + turn);
            if (angle_ > 4095) angle_ -= 4096;
        } else if (plain_[kLeft]) {
            angle_ = ftol(float(angle_) - turn);
            if (angle_ < 0) angle_ += 4096;
        } else if (fast_[kRight]) {
            angle_ = ftol(turn + turn + float(angle_));
            if (angle_ > 4095) angle_ -= 4096;
        } else if (fast_[kLeft]) {
            angle_ = ftol(float(angle_) - (turn + turn));
            if (angle_ < 0) angle_ += 4096;
        }
        int32_t nr = row_, nc = col_;
        bool moved = false, gliding = false;
        pushed_ = false;
        const size_t a = size_t(angle_ & 0xfff);
        if (plain_[kForward] || (inView_ && leftButton)) {
            nr = row_ - ftol(sine[a] * stepSize);
            nc = col_ + ftol(cosine[a] * stepSize);
            moved = true;
        } else if (plain_[kBack] || (inView_ && rightButton)) {
            nr = row_ + ftol(sine[a] * stepSize);
            nc = col_ - ftol(cosine[a] * stepSize);
            moved = true;
        } else if (fast_[kForward]) {
            const float s = sine[a] * stepSize, c = cosine[a] * stepSize;
            nr = row_ - ftol(s + s);
            nc = col_ + ftol(c + c);
            moved = true;
        } else if (fast_[kBack]) {
            const float s = sine[a] * stepSize, c = cosine[a] * stepSize;
            nr = row_ + ftol(s + s);
            nc = col_ - ftol(c + c);
            moved = true;
        } else if (pusherHere()) {
            const uint32_t info = maps_.info[RaycastMaps::at(row_ >> 7, col_ >> 7)];
            const int32_t push = ftol(double(stepSize) * 0.75);
            switch ((info >> 8) & 0xff) {
                case 0: nr = row_ + push; moved = true; break;
                case 1: nc = col_ + push; moved = true; break;
                case 2: nr = row_ - push; moved = true; break;
                case 3: nc = col_ - push; moved = true; break;
                default: break;
            }
            pushed_ = true;
        } else if (now > glideNext_ && glideSteps_ > 0) {
            accR_ -= stepR_;
            dR_ = accR_ >> 16;
            accC_ -= stepC_;
            dC_ = accC_ >> 16;
            nr = row_ + dR_;
            nc = col_ + dC_;
            moved = true;
            glideNext_ = now + 40;
            gliding = true;
            --glideSteps_;
        }
        if (!moved) return;
        const auto clampPlace = [](int32_t v) { return std::min(std::max(v, 192), 21056); };
        nr = clampPlace(nr);
        nc = clampPlace(nc);
        // (The neighbors of the cell, doors counting as open.)
        const auto neighbor = [&](int r, int c) {
            const uint32_t w = wallAt(r, c);
            return (w & kDoor) ? 0u : w;
        };
        int cr = nr >> 7, cc = nc >> 7, fr = nr & 0x7f, fc = nc & 0x7f;
        if (!ghost_) {
            if (neighbor(cr, cc + 1) && fc > 79) nc = (nc & 0xff80) + 79;
            if (neighbor(cr, cc - 1) && fc < 49) nc = (nc & 0xff80) + 49;
            if (neighbor(cr - 1, cc) && fr < 49) nr = (nr & 0xff80) + 49;
            if (neighbor(cr + 1, cc) && fr > 79) nr = (nr & 0xff80) + 79;
        }
        nr = clampPlace(nr);
        nc = clampPlace(nc);
        cr = nr >> 7;
        cc = nc >> 7;
        fr = nr & 0x7f;
        fc = nc & 0x7f;
        if (!ghost_) {
            const uint32_t east = neighbor(cr, cc + 1), west = neighbor(cr, cc - 1), north = neighbor(cr - 1, cc), south = neighbor(cr + 1, cc);
            if (neighbor(cr - 1, cc + 1) && !east && !north && fc > 107 && fr < 21) return;
            if (neighbor(cr + 1, cc + 1) && !east && !south && fc > 107 && fr > 107) return;
            if (neighbor(cr - 1, cc - 1) && !west && !north && fc < 21 && fr < 21) return;
            if (neighbor(cr + 1, cc - 1) && !west && !south && fc < 21 && fr > 107) return;
        }
        if (!gliding) {
            // (The glide: the move's rest, a tenth less every 40 ms for ten steps, in 16.16.)
            dR_ = nr - row_;
            dC_ = nc - col_;
            accR_ = int32_t(uint32_t(dR_) << 16);
            accC_ = int32_t(uint32_t(dC_) << 16);
            stepR_ = ftol(float(dR_) / 10.0f * 65536.0f);
            stepC_ = ftol(float(dC_) / 10.0f * 65536.0f);
            glideNext_ = now + 40;
            glideSteps_ = 10;
        }
        row_ = nr;
        col_ = nc;
    }

    // A pusher under the player (info 3), its switch (the top nibble), if any, on. (No builder places one.)
    bool pusherHere() const {
        const uint32_t info = maps_.info[RaycastMaps::at(row_ >> 7, col_ >> 7)];
        if ((info & 0xff) != 3) return false;
        const int id = int((info >> 28) & 0xf);
        if (id == 0) return true;
        for (const Switch& s : switches_) {
            if (s.id == id) return s.on;
        }
        return false;
    }

    // Switches: stepped onto while armed, turned over, the maze relit and the switch sound played; armed again once
    // stepped off.
    void switches(Engine& e) {
        const int cr = row_ >> 7, cc = col_ >> 7;
        for (Switch& s : switches_) {
            const bool on = s.row == cr && s.col == cc;
            if (!s.armed) {
                if (!on) s.armed = true;
                continue;
            }
            if (!on) continue;
            s.on = !s.on;
            relight(s);
            s.armed = false;
            if (!silentName(switchSound_)) e.playSound(switchSound_, switchChannel_, slot_.loops, slot_.volume);
        }
    }
    // Every cell of the switch's quadrant: on, full light (the quadrant nibble alone); off, its light as built.
    void relight(const Switch& s) {
        for (size_t i = 0; i < maps_.wallLight.size(); ++i) {
            if (((maps_.wallLight[i] >> 12) & 0xf) == s.id) maps_.wallLight[i] = s.on ? uint16_t(maps_.wallLight[i] & 0xf000) : maps_.wallLightKept[i];
            if (((maps_.fcLight[i] >> 12) & 0xf) == s.id) maps_.fcLight[i] = s.on ? uint16_t(maps_.fcLight[i] & 0xf000) : maps_.fcLightKept[i];
        }
    }
    void pusherSound(Engine& e) {
        if (silentName(pusherSound_)) return;
        const bool playing = e.soundPlaying(pusherChannel_);
        if (pushed_ && !playing) e.playSound(pusherSound_, pusherChannel_, slot_.loops, slot_.volume);
        else if (!pushed_ && playing) e.stopSound(pusherChannel_);
    }

    // ── the map in the text box ──
    void buildMap() {
        const int fw = 2 * (2 * width_ + 1), fh = 2 * (2 * height_ + 1);
        map_ = std::make_shared<Surface>(2 * fw, 2 * fh, rgb(0, 0, 0));
        for (int r = 0; r < fh; ++r) {
            for (int c = 0; c < fw; ++c) {
                const uint32_t w = maps_.wall[RaycastMaps::at(r, c)], info = maps_.info[RaycastMaps::at(r, c)] & 0xff;
                int color = -1;
                if (w & kWall) color = 0;
                if (w != 0 && !(w & kWall)) color = 5;
                if (w & (kRecessVertical | kRecessHorizontal)) color = 6;
                if (w & kSeeThrough) color = 7;
                if (w & kMasked) color = 8;
                if (info == 2) color = 3;
                if (info == 3) color = 9;
                if (w & kDoor) color = 2;
                if (info == 1) color = 4;
                if (color < 0) continue;
                fill(*map_, Rect{2 * c, 2 * r, 2 * c + 2, 2 * r + 2}, mapColors_[size_t(color)]);
            }
        }
        mapCell_ = {-1, -1};
    }
    // State 0 shows it (the text box cleared black, the map at its top left, the player's 2 x 2 square); state 1 moves
    // the square as the player's cell changes; state 2 hides it, setting the game's flag 1001.
    void updateMap(Engine& e) {
        if (mapState_ == 2) {
            mapShown_ = false;
            shownMap_.reset();
            e.setFlag(1001, 1);
            return;
        }
        const std::pair<int, int> at{row_ >> 7, col_ >> 7};
        if (mapState_ == 0 || at != mapCell_ || !shownMap_) {
            auto shown = std::make_shared<Surface>(*map_);
            fill(*shown, Rect{2 * at.second, 2 * at.first, 2 * at.second + 2, 2 * at.first + 2}, mapColors_[1]);
            shownMap_ = shown;
            mapCell_ = at;
        }
        mapState_ = 1;
    }

    // ── DrawMaze ──
    // The distance to a hit: by the octant of the angle (rounded to the nearest eighth of a turn), across the columns
    // or across the rows, made straight by the column's own angle.
    float hitDistance(int32_t a, int32_t octantLow, int32_t off, float hr, float hc) const {
        const auto& sine = sineTable();
        const auto& cosine = cosineTable();
        const int32_t q = (a + (octantLow & 0x1ff)) >> 9;
        const size_t idx = size_t((a - q * 2048) & 0xfff);
        if ((q & 3) == 0 || (q & 3) == 3) return std::fabs((hc - float(col_)) / cosine[idx]) * cosine[size_t(off & 0xfff)];
        return std::fabs((hr - float(row_)) / sine[idx]) * cosine[size_t(off & 0xfff)];
    }
    int32_t wordAt(float distance, int r, int c) const {
        if (!(distance < maxDistance()) || r < 0 || c < 0 || r >= RaycastMaps::kSide || c >= RaycastMaps::kSide) return -1;
        return int32_t(maps_.wall[RaycastMaps::at(r, c)]);
    }
    static float maxDistance() {
        static const float d = float(std::sqrt(double((166 * 128.0f) * (166 * 128.0f)) * 2.0));
        return d;
    }
    static float nextEdge(float p, float d) { return d > 0 ? float((ftol(p) & 0xff80) + 128) : float((ftol(p) & 0xff80) - 1); }

    void drawMaze() {
        const auto& sine = sineTable();
        const auto& cosine = cosineTable();
        const uint8_t mark = uint8_t(zMark_ + 1);
        depth_.assign(kZWidth, 0.0f);
        for (int32_t x = l_; x <= r_; ++x) {
            const int32_t off = colAngle_[size_t(x)];
            int32_t a = angle_ + off;
            if (a > 4095) a -= 4096;
            float dR = -1024.0f * sine[size_t(a & 0xfff)], dC = 1024.0f * cosine[size_t(a & 0xfff)];
            if (dR == 0.0f) dR = 0.001f;
            if (dC == 0.0f) dC = 0.001f;
            float slope = dC / dR;
            if (slope == 0.0f) slope = 0.001f;
            float pR = float(row_), pC = float(col_);
            int32_t limit = b_;
            bool painted = false, done = false;
            for (int guard = 0; !done && guard < 4096; ++guard) {
                // The row grid's next hit and the column grid's.
                float eR = nextEdge(pR, dR);
                float hC = (eR - pR) * slope + pC;
                float dRow = hitDistance(a, a, off, eR, hC);
                float eC = nextEdge(pC, dC);
                float hR = (eC - pC) / slope + pR;
                float dCol = hitDistance(a, a, off, hR, eC);
                const int rowR = ftol(eR) >> 7, rowC = ftol(hC / 128.0f);
                const int colR = ftol(hR / 128.0f), colC = ftol(eC) >> 7;
                const int32_t rowWord = wordAt(dRow, rowR, rowC), colWord = wordAt(dCol, colR, colC);
                if (rowWord == -1 && colWord == -1) break;  // (the original's fatal error: the ray left the map)
                // The column hit on a horizontally recessed wall: half a cell on (the row hit too when it is the same
                // wall); a near tie at the texture's edge given to the row hit.
                if (colWord > 0 && (uint32_t(colWord) & kRecessHorizontal)) {
                    const float nC = nextEdge(eC, dC), nR = (nC - eC) / slope + hR;
                    eC = float((nC - eC) / 2.0 + eC);
                    hR = float((nR - hR) / 2.0 + hR);
                    dCol = hitDistance(a, a, off, hR, eC);
                    if (rowWord == colWord) {
                        const float mR = nextEdge(eR, dR), mC = (mR - eR) * slope + hC;
                        eR = float((mR - eR) / 2.0 + eR);
                        hC = float((mC - hC) / 2.0 + hC);
                        dRow = hitDistance(a, a, off, eR, hC);
                    }
                    const int t = ftol(hR) & 0x7f;
                    if (dCol < dRow && dRow - dCol < 12.0f && (t == 0 || t == 127)) dCol = dRow + 1.0f;
                }
                // The row hit on a vertically recessed wall, likewise. (The original's slip, kept as is: the octant for
                // these two distances is taken from the column's angle's low 9 bits, not the ray's.)
                if (rowWord > 0 && (uint32_t(rowWord) & kRecessVertical)) {
                    const float mR = nextEdge(eR, dR), mC = (mR - eR) * slope + hC;
                    eR = float((mR - eR) / 2.0 + eR);
                    hC = float((mC - hC) / 2.0 + hC);
                    dRow = hitDistance(a, off, off, eR, hC);
                    if (rowWord == colWord) {
                        const float nC = nextEdge(eC, dC), nR = (nC - eC) / slope + hR;
                        eC = float((nC - eC) / 2.0 + eC);
                        hR = float((nR - hR) / 2.0 + hR);
                        dCol = hitDistance(a, off, off, hR, eC);
                    }
                    const int t = ftol(hC) & 0x7f;
                    if (dRow < dCol && dCol - dRow < 12.0f && (t == 0 || t == 127)) dRow = dCol + 1.0f;
                }
                int32_t w = 0, texColumn = 0, cellR = 0, cellC = 0;
                float depth = 0;
                if (dRow < dCol) {
                    pR = eR;
                    pC = hC;
                    w = rowWord;
                    if (w <= 0 || (uint32_t(w) & kRecessHorizontal)) continue;
                    texColumn = ftol(pC) & 0x7f;
                    if (0 < a && a < 2048) texColumn = 127 - texColumn;
                    cellR = rowR;
                    cellC = rowC;
                    depth = dRow;
                } else {
                    pR = hR;
                    pC = eC;
                    w = colWord;
                    if (w <= 0 || (uint32_t(w) & kRecessVertical)) continue;
                    texColumn = ftol(pR) & 0x7f;
                    if (a < 1024 || a > 3072) texColumn = 127 - texColumn;
                    cellR = colR;
                    cellC = colC;
                    depth = dCol;
                }
                if (depth < 1.0f) depth = 1.0f;
                depth_[size_t(x)] = depth;
                const uint32_t word = uint32_t(w);
                const bool seeThrough = (word & kSeeThrough) != 0, masked = (word & kMasked) != 0;
                int32_t heightH = 0;
                if ((word & kWall) && !seeThrough && !masked) {
                    done = true;
                    heightH = wallTop_;
                } else {
                    heightH = maps_.height[RaycastMaps::at(cellR, cellC)];
                }
                int64_t colH = ftol(std::ceil(192.0 * heightH / depth));
                if (colH == 0) colH = 1;
                int64_t bottom = ftol(std::ceil(192.0 * eye_ / depth + cy_));
                int64_t top = bottom - colH + 1;
                uint32_t v = uint32_t(wallTop_ - 1);
                int64_t count = colH;
                int64_t texels = heightH;
                const float ratio = float(heightH) / float(colH);
                if (top < t_) {
                    const int64_t n = t_ - top;
                    count -= n;
                    texels -= ftol(std::ceil(double(n) * ratio));
                    top = t_;
                }
                if (bottom > limit) {
                    const int64_t n = bottom - limit;
                    count -= n;
                    texels -= ftol(std::ceil(double(n) * ratio));
                    v -= uint32_t(ftol(std::floor(double(n) * ratio)));
                    bottom = limit;
                }
                if (count >= 2) {
                    const uint32_t vstep = uint32_t(ftol(float(texels) / float(count) * 65536.0f));
                    v <<= 16;
                    const int32_t di = ftol(depth);
                    const int band = di >= 0 && di < kBands ? bands_[size_t(di)] : 7;
                    const uint16_t light = maps_.wallLight[RaycastMaps::at(cellR, cellC)];
                    const int shade[3] = {std::min((light & 0xf) + band, 7), std::min(((light >> 4) & 0xf) + band, 7),
                                          std::min(((light >> 8) & 0xf) + band, 7)};
                    for (int64_t i = 0; i < count; ++i) {
                        const int64_t y = bottom - i;
                        const uint32_t row = v >> 16;
                        int seg = 0;
                        int32_t texRow = 0;
                        if (wallH_ >= 3) {
                            seg = row >= 256 ? 0 : row >= 128 ? 1 : 2;
                            texRow = int32_t(seg == 2 ? row : row & 127);
                        } else if (wallH_ == 2) {
                            seg = row >= 128 ? 0 : 1;
                            texRow = int32_t(seg == 0 ? row & 127 : row);
                        } else {
                            texRow = int32_t(row);
                        }
                        if (wallH_ == 1) {
                            if (v > vstep) v -= vstep;
                        } else {
                            v -= vstep;
                        }
                        if (y < 0 || y >= kZHeight) continue;
                        const uint32_t segByte = (word >> (8 * seg)) & 0xff;
                        if (segByte == 0) continue;  // (a see-through segment; a solid one is
                                                     // never shown, see validateMap)
                        const RaycastTexture* tex = nullptr;
                        if (segByte & 0x80) tex = (segByte & 0x7f) < specials_.size() ? &specials_[segByte & 0x7f] : nullptr;
                        else tex = segByte < walls_.size() ? &walls_[segByte] : nullptr;
                        if (tex == nullptr || !tex->loaded()) continue;
                        const uint16_t texel = tex->at(shade[seg], texRow, texColumn);
                        if (masked && texel == kKey565) continue;
                        const size_t zi = size_t(y) * kZWidth + size_t(x);
                        if (painted && zbuf_[zi] == mark) continue;
                        const size_t fi = size_t(y - t_) * size_t(w_ + 1) + size_t(x - l_);
                        frame_[fi] = texel;
                        drawn_[fi] = 1;
                        zbuf_[zi] = mark;
                    }
                }
                if (!seeThrough && !masked) {
                    limit = int32_t(std::min<int64_t>(limit, top));
                    painted = false;
                } else {
                    painted = true;
                    limit = std::min(limit, b_);
                }
            }
        }
        drawFloors(mark);
        zMark_ = uint8_t(zMark_ + 2);
        if (zMark_ == 250) {
            std::fill(zbuf_.begin(), zbuf_.end(), uint8_t(0));
            zMark_ = 0;
        }
    }

    // The floors and ceilings, row by row from five rows under the middle down (the ceiling's row mirrored above), each
    // pixel shaded by its cell's light alone; not over a wall drawn this frame.
    void drawFloors(uint8_t mark) {
        const auto& sine = sineTable();
        const auto& cosine = cosineTable();
        int32_t la = angle_ + leftAngle_, ra = angle_ + rightAngle_;
        if (la > 4095) la -= 4096;
        if (ra > 4095) ra -= 4096;
        const float w = float(std::max(w_, 1));
        const auto ends = [&](float dist, int32_t& acR, int32_t& acC, int32_t& sR, int32_t& sC) {
            const float L = dist / cosine[size_t(leftAngle_ & 0xfff)];
            const float rowL = -L * sine[size_t(la & 0xfff)] + float(row_), colL = L * cosine[size_t(la & 0xfff)] + float(col_);
            const float R = dist / cosine[size_t(rightAngle_ & 0xfff)];
            const float rowR = -R * sine[size_t(ra & 0xfff)] + float(row_), colR = R * cosine[size_t(ra & 0xfff)] + float(col_);
            sR = ftol((rowR - rowL) / w * 65536.0f);
            sC = ftol((colR - colL) / w * 65536.0f);
            acR = ftol(rowL * 65536.0f);
            acC = ftol(colL * 65536.0f);
        };
        for (int32_t y = cy_ + 5; y <= b_; ++y) {
            const int32_t m = cy_ - (y - cy_) + 1;
            const float fd = 192.0f / float(y - cy_) * float(eye_);
            const float cd = 192.0f / float(cy_ - m) * float(wallTop_ - eye_);
            int32_t fR = 0, fC = 0, fsR = 0, fsC = 0, cR = 0, cC = 0, csR = 0, csC = 0;
            ends(fd, fR, fC, fsR, fsC);
            ends(cd, cR, cC, csR, csC);
            for (int32_t x = l_; x <= r_; ++x) {
                plane(y, x, fR, fC, mark, true);
                plane(m, x, cR, cC, mark, false);
                fR = int32_t(uint32_t(fR) + uint32_t(fsR));
                fC = int32_t(uint32_t(fC) + uint32_t(fsC));
                cR = int32_t(uint32_t(cR) + uint32_t(csR));
                cC = int32_t(uint32_t(cC) + uint32_t(csC));
            }
        }
    }
    void plane(int32_t y, int32_t x, int32_t acR, int32_t acC, uint8_t mark, bool isFloor) {
        if (y < t_ || y > b_ || y >= kZHeight) return;
        if (zbuf_[size_t(y) * kZWidth + size_t(x)] == mark) return;
        const int r = (acR >> 23) & 0xff, c = (acC >> 23) & 0xff;
        // (In game 3: the cell is the map's entry row x 166 + column, each cut to a byte, so a column past 165 reads on
        // into the next row's start. Past the map's last entry (a cell row cut from a negative row, or row 165 past
        // column 165) the original reads the heap after each map's allocation as the texture index and the light level,
        // so the pixel it draws is leftover memory, emergent and no fallback: by DD-031 the pixel
        // takes leftover.h's 16-bit color, kColor565 (magenta). Reached on the ceiling row or two above a far wall's
        // top, which the wall's rounding leaves to the ceiling, when the top border is far enough away.)
        const size_t i = size_t(r) * RaycastMaps::kSide + size_t(c);
        const size_t fi = size_t(y - t_) * size_t(w_ + 1) + size_t(x - l_);
        if (i >= maps_.fcLight.size()) {
            frame_[fi] = krol::leftover::kColor565;
            drawn_[fi] = 1;
            return;
        }
        const uint16_t light = maps_.fcLight[i];
        const int level = isFloor ? (light & 0xf) : ((light >> 4) & 0xf);
        const uint16_t index = isFloor ? maps_.floor[i] : maps_.ceiling[i];
        const std::vector<RaycastTexture>& set = isFloor ? floors_ : ceilings_;
        if (index >= set.size() || !set[index].loaded()) return;
        frame_[fi] = set[index].at(level, (acR >> 16) & 127, (acC >> 16) & 127);
        drawn_[fi] = 1;
    }

    // The picture drawn this frame over the scene (a pixel not drawn since the last full redraw left clear, the scene
    // showing through), and the map in the text box while shown.
    void show(Engine& e) {
        auto out = std::make_shared<Surface>(w_ + 1, h_ + 1);
        for (size_t i = 0; i < frame_.size() && i < out->pixels.size(); ++i) out->pixels[i] = drawn_[i] ? from565(frame_[i]) : 0u;
        e.draw({100, out, out->bounds(), l_, t_});
        if (mapShown_ && shownMap_) e.drawInTextBox(shownMap_);
    }

    // The record.
    uint16_t width_ = 5, height_ = 5;
    uint8_t wallH_ = 3;
    std::string switchSound_, pusherSound_;
    uint16_t switchChannel_ = 0, pusherChannel_ = 0;
    SoundRef slot_, solveSound_;
    Outcome solved_;
    // The maze.
    RaycastMaps maps_;
    std::vector<RaycastTexture> walls_, specials_, floors_, ceilings_;
    std::vector<std::pair<int, int>> exits_;
    std::vector<Switch> switches_;
    bool running_ = false;
    int exitStage_ = 0;
    int32_t row_ = 0, col_ = 0, angle_ = 0;
    int32_t wallTop_ = 384, eye_ = 88;
    float factor_ = 5.5f, altMax_ = 23.0f;
    // The view.
    int viewIndex_ = 0, viewDir_ = 1;
    int32_t l_ = 0, t_ = 0, r_ = 0, b_ = 0, w_ = 0, h_ = 0, cx_ = 0, cy_ = 0;
    std::vector<int32_t> colAngle_;
    int32_t leftAngle_ = 0, rightAngle_ = 0;
    std::vector<uint8_t> bands_, zbuf_;
    uint8_t zMark_ = 0;
    std::vector<uint16_t> frame_;
    std::vector<uint8_t> drawn_;  // (a pixel of frame_ drawn since the last full redraw)
    std::vector<float> depth_;
    // The step's state.
    int32_t prevX_ = 0, prevY_ = 0;
    bool inView_ = false;
    int32_t watchX_ = 0, watchY_ = 0;  // (the pointer's place as its watch last took it, see watchPointer)
    bool watchPause_ = false;
    int32_t watchLeft_ = 0, watchTop_ = 0, watchRight_ = 0, watchBottom_ = 0;  // (the picture its last look took)
    bool watchRectFromJump_ = false;  // (the set-up's jump took the picture last, at jumpX_, jumpY_ in the frame)
    int32_t jumpX_ = 0, jumpY_ = 0;
    std::array<bool, 4> plain_{}, fast_{};
    bool keyR_ = false, keyM_ = false, keyPgUp_ = false, keyPgDn_ = false, keyHome_ = false;
    bool ghost_ = false, pushed_ = false;
    int32_t accR_ = 0, accC_ = 0, stepR_ = 0, stepC_ = 0, dR_ = 0, dC_ = 0, glideSteps_ = 0;
    uint32_t glideNext_ = 0;
    // The map.
    std::array<uint32_t, 10> mapColors_{};
    std::shared_ptr<Surface> map_;
    std::shared_ptr<const Surface> shownMap_;
    int mapState_ = 0;
    bool mapShown_ = false;
    std::pair<int, int> mapCell_{-1, -1};
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/raycast_maze.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

}  // namespace

std::unique_ptr<Record> detail::makeRaycastPuzzle() { return std::make_unique<RaycastPuzzle>(); }

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/raycast_maze.inc"
#endif
