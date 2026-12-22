// Part of the Krolmeister Project (2019-2026).

#include "outline.h"

namespace krol::game {

namespace outline_detail {

// A grid of yes and no over an area of the picture.
struct Mask {
    int32_t left = 0, top = 0, width = 0, height = 0;
    std::vector<uint8_t> at;
    Mask(const Rect& area) : left(area.left), top(area.top), width(area.width()), height(area.height()), at(size_t(std::max(area.width(), 0)) * size_t(std::max(area.height(), 0)), 0) {}
    bool in(int32_t x, int32_t y) const { return x >= 0 && y >= 0 && x < width && y < height; }
    uint8_t get(int32_t x, int32_t y) const { return in(x, y) ? at[size_t(y) * width + x] : 0; }
    uint8_t& set(int32_t x, int32_t y) { return at[size_t(y) * width + x]; }
    size_t count() const { return size_t(std::count_if(at.begin(), at.end(), [](uint8_t v) { return v != 0; })); }
};

// Keeps a cell only if most of the nine cells about it are set (which fills pinholes and drops specks).
inline void settle(Mask& m, int rounds) {
    for (int round = 0; round < rounds; ++round) {
        std::vector<uint8_t> next(m.at.size(), 0);
        for (int32_t y = 0; y < m.height; ++y) {
            for (int32_t x = 0; x < m.width; ++x) {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) n += m.get(x + dx, y + dy) ? 1 : 0;
                }
                next[size_t(y) * m.width + x] = n >= 5 ? 1 : 0;
            }
        }
        m.at.swap(next);
    }
}

// Grows the set cells by one cell in every direction, the given number of times.
inline void grow(Mask& m, int rounds) {
    for (int round = 0; round < rounds; ++round) {
        std::vector<uint8_t> next = m.at;
        for (int32_t y = 0; y < m.height; ++y) {
            for (int32_t x = 0; x < m.width; ++x) {
                if (m.get(x, y)) continue;
                if (m.get(x - 1, y) || m.get(x + 1, y) || m.get(x, y - 1) || m.get(x, y + 1)) next[size_t(y) * m.width + x] = 1;
            }
        }
        m.at.swap(next);
    }
}

// The mask's pieces (cells joined across their sides): each set cell's piece number (from 1; 0 for a cell not set),
// and per piece its size, the sums of its cells' places across and down, and how many of its cells lie inside an
// area (given in the mask's own cells; none without one). Entry 0 of each list stands for no piece.
struct Pieces {
    std::vector<int32_t> label;
    std::vector<size_t> sizes{0}, inside{0};
    std::vector<double> sumX{0}, sumY{0};
    size_t total = 0;
};

inline Pieces findPieces(const Mask& m, const Rect* area = nullptr) {
    Pieces p;
    p.label.assign(m.at.size(), 0);
    std::vector<int32_t> stack;
    for (int32_t start = 0; start < int32_t(m.at.size()); ++start) {
        if (!m.at[size_t(start)] || p.label[size_t(start)]) continue;
        const int32_t id = int32_t(p.sizes.size());
        p.sizes.push_back(0);
        p.inside.push_back(0);
        p.sumX.push_back(0);
        p.sumY.push_back(0);
        stack.push_back(start);
        p.label[size_t(start)] = id;
        while (!stack.empty()) {
            const int32_t cell = stack.back();
            stack.pop_back();
            const int32_t x = cell % m.width, y = cell / m.width;
            ++p.sizes[size_t(id)];
            ++p.total;
            p.sumX[size_t(id)] += x;
            p.sumY[size_t(id)] += y;
            if (area && area->contains(x, y)) ++p.inside[size_t(id)];
            const int32_t next[4][2] = {{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}};
            for (const auto& n : next) {
                if (!m.in(n[0], n[1])) continue;
                const size_t at = size_t(n[1]) * m.width + n[0];
                if (!m.at[at] || p.label[at]) continue;
                p.label[at] = id;
                stack.push_back(int32_t(at));
            }
        }
    }
    return p;
}

// Leaves only one piece of the mask: the one that scores best by its size and by how near the middle it
// lies. Returns that piece's share of all the cells that were set (0 if none were).
inline float keepBestPiece(Mask& m) {
    const Pieces p = findPieces(m);
    const std::vector<int32_t>& label = p.label;
    const std::vector<size_t>& sizes = p.sizes;
    const std::vector<double>& sumX = p.sumX;
    const std::vector<double>& sumY = p.sumY;
    if (p.total == 0) return 0;
    int32_t best = 0;
    double bestScore = -1;
    const double halfDiagonal = std::sqrt(double(m.width) * m.width + double(m.height) * m.height) / 2;
    for (size_t id = 1; id < sizes.size(); ++id) {
        const double cx = sumX[id] / sizes[id] - m.width / 2.0, cy = sumY[id] / sizes[id] - m.height / 2.0;
        const double score = double(sizes[id]) * (1.0 - 0.7 * std::min(1.0, std::sqrt(cx * cx + cy * cy) / halfDiagonal));
        if (score > bestScore) {
            bestScore = score;
            best = int32_t(id);
        }
    }
    for (size_t i = 0; i < m.at.size(); ++i) m.at[i] = label[i] == best ? 1 : 0;
    return float(sizes[size_t(best)]) / float(p.total);
}

// Sets every cell that the piece shuts in (cells that cannot be reached from the edge of the grid).
inline void fillHoles(Mask& m) {
    std::vector<uint8_t> outside(m.at.size(), 0);
    std::vector<int32_t> stack;
    const auto seed = [&](int32_t x, int32_t y) {
        const size_t at = size_t(y) * m.width + x;
        if (m.at[at] || outside[at]) return;
        outside[at] = 1;
        stack.push_back(int32_t(at));
    };
    for (int32_t x = 0; x < m.width; ++x) {
        seed(x, 0);
        seed(x, m.height - 1);
    }
    for (int32_t y = 0; y < m.height; ++y) {
        seed(0, y);
        seed(m.width - 1, y);
    }
    while (!stack.empty()) {
        const int32_t cell = stack.back();
        stack.pop_back();
        const int32_t x = cell % m.width, y = cell / m.width;
        if (x > 0) seed(x - 1, y);
        if (x + 1 < m.width) seed(x + 1, y);
        if (y > 0) seed(x, y - 1);
        if (y + 1 < m.height) seed(x, y + 1);
    }
    for (size_t i = 0; i < m.at.size(); ++i) m.at[i] = m.at[i] || !outside[i] ? 1 : 0;
}

// How far a point lies from the line through two others.
inline double offLine(const std::pair<int32_t, int32_t>& p, const std::pair<int32_t, int32_t>& a, const std::pair<int32_t, int32_t>& b) {
    const double dx = b.first - a.first, dy = b.second - a.second;
    const double length = std::sqrt(dx * dx + dy * dy);
    if (length == 0) return std::sqrt(double(p.first - a.first) * (p.first - a.first) + double(p.second - a.second) * (p.second - a.second));
    return std::fabs(dy * (p.first - a.first) - dx * (p.second - a.second)) / length;
}

// Drops the points of a run that lie within a tolerance of the straight line between its ends (the usual
// method for thinning a traced line: split at the farthest point, and again in each half).
inline void thin(const std::vector<std::pair<int32_t, int32_t>>& in, size_t first, size_t last, double tolerance, std::vector<uint8_t>& keep) {
    if (last <= first + 1) return;
    double worst = 0;
    size_t at = first;
    for (size_t i = first + 1; i < last; ++i) {
        const double d = offLine(in[i], in[first], in[last]);
        if (d > worst) {
            worst = d;
            at = i;
        }
    }
    if (worst <= tolerance) return;
    keep[at] = 1;
    thin(in, first, at, tolerance, keep);
    thin(in, at, last, tolerance, keep);
}

// Walks round the edge of the one piece in a mask and gives its outline as a closed shape of few points.
inline std::vector<std::pair<int32_t, int32_t>> trace(const Mask& m, size_t mostPoints) {
    std::vector<std::pair<int32_t, int32_t>> walked;
    int32_t sx = -1, sy = -1;
    for (int32_t y = 0; y < m.height && sx < 0; ++y) {
        for (int32_t x = 0; x < m.width; ++x) {
            if (m.get(x, y)) {
                sx = x;
                sy = y;
                break;
            }
        }
    }
    if (sx < 0) return walked;
    // The eight neighbors, clockwise from the one to the west; the walk keeps the piece on its right.
    static const int32_t dirs[8][2] = {{-1, 0}, {-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}};
    int32_t x = sx, y = sy, from = 0;
    const size_t limit = size_t(m.width + m.height) * 8 + 64;
    do {
        walked.emplace_back(x + m.left, y + m.top);
        int found = -1;
        for (int step = 0; step < 8; ++step) {
            const int d = (from + step) % 8;
            if (m.get(x + dirs[d][0], y + dirs[d][1])) {
                found = d;
                break;
            }
        }
        if (found < 0) break;  // a single cell
        x += dirs[found][0];
        y += dirs[found][1];
        from = (found + 5) % 8;  // begin the next look just past the cell the last look ended on
    } while ((x != sx || y != sy) && walked.size() < limit);
    if (walked.size() < 4) return walked;
    // Thinned until few enough points are left, with a wider tolerance each time.
    std::vector<std::pair<int32_t, int32_t>> out;
    for (double tolerance = 0.6; tolerance < 12.0; tolerance *= 1.4) {
        std::vector<uint8_t> keep(walked.size(), 0);
        const size_t half = walked.size() / 2;
        keep[0] = keep[half] = 1;
        thin(walked, 0, half, tolerance, keep);
        thin(walked, half, walked.size() - 1, tolerance, keep);
        keep[walked.size() - 1] = 1;
        out.clear();
        for (size_t i = 0; i < walked.size(); ++i) {
            if (keep[i]) out.push_back(walked[i]);
        }
        if (out.size() <= mostPoints) break;
    }
    return out;
}

inline int32_t brightness(uint32_t p) { return int32_t((p & 0xFF) * 2 + ((p >> 8) & 0xFF) * 5 + ((p >> 16) & 0xFF)) / 8; }

inline float ramp(float v, float from, float to) { return std::clamp((v - from) / (to - from), 0.0f, 1.0f); }

}  // namespace outline_detail

// ── outlines of what the game draws ──────────────────────────────────────

// A closed shape cut down to what of it lies within a rectangle (the usual way: against each side in turn).
std::vector<std::pair<int32_t, int32_t>> withinRect(std::vector<std::pair<int32_t, int32_t>> shape, const Rect& r) {
    for (int side = 0; side < 4 && !shape.empty(); ++side) {
        const auto in = [&](const std::pair<int32_t, int32_t>& p) {
            return side == 0 ? p.first >= r.left : side == 1 ? p.first <= r.right - 1 : side == 2 ? p.second >= r.top : p.second <= r.bottom - 1;
        };
        const auto cross = [&](const std::pair<int32_t, int32_t>& a, const std::pair<int32_t, int32_t>& b) {
            if (side < 2) {
                const int32_t x = side == 0 ? r.left : r.right - 1;
                return std::pair<int32_t, int32_t>{x, a.second + int32_t(int64_t(b.second - a.second) * (x - a.first) / (b.first - a.first))};
            }
            const int32_t y = side == 2 ? r.top : r.bottom - 1;
            return std::pair<int32_t, int32_t>{a.first + int32_t(int64_t(b.first - a.first) * (y - a.second) / (b.second - a.second)), y};
        };
        std::vector<std::pair<int32_t, int32_t>> next;
        for (size_t i = 0; i < shape.size(); ++i) {
            const auto& a = shape[i];
            const auto& b = shape[(i + 1) % shape.size()];
            if (in(a)) next.push_back(a);
            if (in(a) != in(b)) next.push_back(cross(a, b));
        }
        shape.swap(next);
    }
    return shape;
}

// Whether a point lies inside a closed shape (by counting the sides a line from it crosses).
bool insideShape(const std::vector<std::pair<int32_t, int32_t>>& shape, int32_t x, int32_t y) {
    bool inside = false;
    for (size_t i = 0, j = shape.size() - 1; i < shape.size(); j = i++) {
        const auto& a = shape[i];
        const auto& b = shape[j];
        if ((a.second > y) != (b.second > y) && double(x) < double(b.first - a.first) * (y - a.second) / double(b.second - a.second) + a.first) inside = !inside;
    }
    return inside;
}

// The outline of what pictures placed in the scene cover within a thing's place. `covered` is as large as
// the scene picture and is not see-through wherever such a picture was drawn. None if they cover too
// little of the place to be the thing, or so nearly all of it that the outline would be the rectangle.
Outline spriteOutline(const Surface& covered, const Rect& place) {
    using namespace outline_detail;
    Outline out;
    const int32_t pad = 3;
    const Rect area = Rect{place.left - pad, place.top - pad, place.right + pad, place.bottom + pad}.clipped(covered.bounds());
    if (area.width() < 6 || area.height() < 6) return out;
    Mask m(area);
    for (int32_t y = 0; y < m.height; ++y) {
        for (int32_t x = 0; x < m.width; ++x) m.set(x, y) = (covered.pixels[size_t(area.top + y) * covered.width + area.left + x] >> 24) != 0 ? 1 : 0;
    }
    const float share = float(m.count()) / float(m.at.size());
    if (share < 0.04f || share > 0.9f) return out;
    keepBestPiece(m);
    fillHoles(m);
    // A picture with no see-through part (a patch of the scene redrawn, say) has only its own rectangle for
    // an outline, which says nothing of the thing's shape: that is left to the estimate.
    int32_t l = m.width, t = m.height, r = -1, b = -1;
    size_t solid = 0;
    for (int32_t y = 0; y < m.height; ++y) {
        for (int32_t x = 0; x < m.width; ++x) {
            if (!m.get(x, y)) continue;
            ++solid;
            l = std::min(l, x);
            r = std::max(r, x);
            t = std::min(t, y);
            b = std::max(b, y);
        }
    }
    if (r < l || double(solid) >= 0.97 * double(r - l + 1) * double(b - t + 1)) return out;
    grow(m, 1);
    out.points = trace(m, 64);
    if (out.points.size() < 4) {
        out.points.clear();
        return out;
    }
    out.how = Outline::How::Exact;
    out.confidence = 1;
    return out;
}

// ── outlines estimated from a picture ────────────────────────────────────

// Leaves only the piece of the mask that has most cells inside an area (given in the mask's own cells).
// Returns how many of that piece's cells are inside the area; `size` receives the piece's size.
inline size_t keepPieceMostIn(outline_detail::Mask& m, const Rect& area, size_t& size) {
    const outline_detail::Pieces p = outline_detail::findPieces(m, &area);
    const std::vector<int32_t>& label = p.label;
    const std::vector<size_t>& sizes = p.sizes;
    const std::vector<size_t>& inside = p.inside;
    size_t best = 0;
    for (size_t id = 1; id < sizes.size(); ++id) {
        if (inside[id] > inside[best]) best = id;
    }
    size = sizes[best];
    for (size_t i = 0; i < m.at.size(); ++i) m.at[i] = best != 0 && label[i] == int32_t(best) ? 1 : 0;
    return inside[best];
}

// Leaves the pieces of the mask that lie mostly within an area and have at least `least` cells in it, and
// returns how many cells of those are in the area.
inline size_t keepPiecesWithin(outline_detail::Mask& m, const Rect& area, size_t least) {
    const outline_detail::Pieces p = outline_detail::findPieces(m, &area);
    const std::vector<int32_t>& label = p.label;
    const std::vector<size_t>& sizes = p.sizes;
    const std::vector<size_t>& inside = p.inside;
    size_t kept = 0;
    std::vector<uint8_t> keep(sizes.size(), 0);
    for (size_t id = 1; id < sizes.size(); ++id) {
        keep[id] = inside[id] >= least && inside[id] * 2 >= sizes[id] ? 1 : 0;
        if (keep[id]) kept += inside[id];
    }
    for (size_t i = 0; i < m.at.size(); ++i) m.at[i] = keep[size_t(label[i])];
    return kept;
}

// Fills the mask out to the smallest shape without hollows or dents that holds all its set cells (their hull).
inline void fillHull(outline_detail::Mask& m) {
    std::vector<std::pair<int32_t, int32_t>> ends;
    for (int32_t y = 0; y < m.height; ++y) {
        int32_t first = -1, last = -1;
        for (int32_t x = 0; x < m.width; ++x) {
            if (!m.get(x, y)) continue;
            if (first < 0) first = x;
            last = x;
        }
        if (first < 0) continue;
        ends.emplace_back(first, y);
        if (last != first) ends.emplace_back(last, y);
    }
    if (ends.size() < 3) return;
    std::sort(ends.begin(), ends.end());
    const auto turn = [](const std::pair<int32_t, int32_t>& o, const std::pair<int32_t, int32_t>& a, const std::pair<int32_t, int32_t>& b) {
        return int64_t(a.first - o.first) * (b.second - o.second) - int64_t(a.second - o.second) * (b.first - o.first);
    };
    std::vector<std::pair<int32_t, int32_t>> hull(ends.size() * 2);
    size_t k = 0;
    for (size_t i = 0; i < ends.size(); ++i) {
        while (k >= 2 && turn(hull[k - 2], hull[k - 1], ends[i]) <= 0) --k;
        hull[k++] = ends[i];
    }
    for (size_t i = ends.size() - 1, lower = k + 1; i > 0; --i) {
        while (k >= lower && turn(hull[k - 2], hull[k - 1], ends[i - 1]) <= 0) --k;
        hull[k++] = ends[i - 1];
    }
    hull.resize(k - 1);
    if (hull.size() < 3) return;
    for (int32_t y = 0; y < m.height; ++y) {
        for (int32_t x = 0; x < m.width; ++x) {
            if (!m.get(x, y) && insideShape(hull, x, y)) m.set(x, y) = 1;
        }
    }
}

namespace outline_detail {

// A least cut between two ends of a network (the usual level-and-blocking-flow method). Cells are numbered
// from 0; each may be tied to the first end ("source") and to the second ("sink"), and to other cells.
class Cut {
public:
    explicit Cut(int cells) : head_(size_t(cells) + 2, -1), source_(cells), sink_(cells + 1) {}
    void tie(int a, int b, int32_t strength) {
        add(a, b, strength);
        add(b, a, strength);
    }
    void ends(int cell, int32_t toSource, int32_t toSink) {
        const int32_t both = std::min(toSource, toSink);  // what would flow straight through is left out
        if (toSource > both) {
            add(source_, cell, toSource - both);
            add(cell, source_, 0);
        }
        if (toSink > both) {
            add(cell, sink_, toSink - both);
            add(sink_, cell, 0);
        }
    }
    void run() {
        std::vector<int> path;
        while (levels()) {
            next_ = head_;
            path.clear();
            int at = source_;
            for (;;) {
                if (at == sink_) {
                    int32_t flow = INT32_MAX;
                    for (int id : path) flow = std::min(flow, edges_[size_t(id)].room);
                    for (int id : path) {
                        edges_[size_t(id)].room -= flow;
                        edges_[size_t(id ^ 1)].room += flow;
                    }
                    size_t keep = 0;
                    while (keep < path.size() && edges_[size_t(path[keep])].room > 0) ++keep;
                    path.resize(keep);
                    at = keep ? edges_[size_t(path[keep - 1])].to : source_;
                    continue;
                }
                int& id = next_[size_t(at)];
                while (id != -1 && !(edges_[size_t(id)].room > 0 && level_[size_t(edges_[size_t(id)].to)] == level_[size_t(at)] + 1)) id = edges_[size_t(id)].next;
                if (id == -1) {
                    if (at == source_) break;
                    level_[size_t(at)] = -1;  // nothing more passes this way in this round
                    const int back = path.back();
                    path.pop_back();
                    at = edges_[size_t(back ^ 1)].to;
                    continue;
                }
                path.push_back(id);
                at = edges_[size_t(id)].to;
            }
        }
    }
    // After run(): whether the cell is left on the source's side of the cut.
    bool withSource(int cell) const { return level_[size_t(cell)] >= 0; }

private:
    struct Edge {
        int to;
        int32_t room;
        int next;
    };
    void add(int a, int b, int32_t room) {
        edges_.push_back({b, room, head_[size_t(a)]});
        head_[size_t(a)] = int(edges_.size()) - 1;
    }
    bool levels() {
        level_.assign(head_.size(), -1);
        std::vector<int> queue{source_};
        level_[size_t(source_)] = 0;
        for (size_t i = 0; i < queue.size(); ++i) {
            const int at = queue[i];
            for (int id = head_[size_t(at)]; id != -1; id = edges_[size_t(id)].next) {
                const Edge& e = edges_[size_t(id)];
                if (e.room <= 0 || level_[size_t(e.to)] >= 0) continue;
                level_[size_t(e.to)] = level_[size_t(at)] + 1;
                queue.push_back(e.to);
            }
        }
        return level_[size_t(sink_)] >= 0;
    }
    std::vector<Edge> edges_;
    std::vector<int> head_, next_, level_;
    int source_, sink_;
};

// A description of a set of colors as a few clusters, each with its middle and its spread.
class ColorModel {
public:
    static constexpr int kClusters = 4;
    // Fitted to the colors whose flag is set; each such color's cluster number is kept in `cluster`.
    void fit(const std::vector<std::array<float, 3>>& colors, const std::vector<uint8_t>& flag, std::vector<uint8_t>& cluster, bool first) {
        if (first) {
            // To begin with: clusters by brightness, in equal shares.
            std::vector<std::pair<float, size_t>> order;
            for (size_t i = 0; i < colors.size(); ++i) {
                if (flag[i]) order.emplace_back(colors[i][0] * 2 + colors[i][1] * 5 + colors[i][2], i);
            }
            std::sort(order.begin(), order.end());
            for (size_t n = 0; n < order.size(); ++n) cluster[order[n].second] = uint8_t(n * kClusters / order.size());
        } else {
            for (size_t i = 0; i < colors.size(); ++i) {
                if (!flag[i]) continue;
                int best = 0;
                double bestFit = -1e300;
                for (int k = 0; k < kClusters; ++k) {
                    const double f = fitOf(colors[i], k);
                    if (f > bestFit) {
                        bestFit = f;
                        best = k;
                    }
                }
                cluster[i] = uint8_t(best);
            }
        }
        double total = 0;
        for (int k = 0; k < kClusters; ++k) {
            double n = 0, sum[3] = {0, 0, 0}, prod[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
            for (size_t i = 0; i < colors.size(); ++i) {
                if (!flag[i] || cluster[i] != k) continue;
                ++n;
                for (int a = 0; a < 3; ++a) {
                    sum[a] += colors[i][size_t(a)];
                    for (int b = 0; b < 3; ++b) prod[a][b] += double(colors[i][size_t(a)]) * colors[i][size_t(b)];
                }
            }
            weight_[k] = n;
            total += n;
            if (n < 1) continue;
            double c[3][3];
            for (int a = 0; a < 3; ++a) {
                mean_[k][a] = sum[a] / n;
            }
            for (int a = 0; a < 3; ++a) {
                // never quite flat
                for (int b = 0; b < 3; ++b) c[a][b] = prod[a][b] / n - mean_[k][a] * mean_[k][b] + (a == b ? 6.0 : 0.0);
            }
            const double det = c[0][0] * (c[1][1] * c[2][2] - c[1][2] * c[2][1]) - c[0][1] * (c[1][0] * c[2][2] - c[1][2] * c[2][0]) +
                               c[0][2] * (c[1][0] * c[2][1] - c[1][1] * c[2][0]);
            const double d = det > 1e-9 ? det : 1e-9;
            inverse_[k][0][0] = (c[1][1] * c[2][2] - c[1][2] * c[2][1]) / d;
            inverse_[k][0][1] = (c[0][2] * c[2][1] - c[0][1] * c[2][2]) / d;
            inverse_[k][0][2] = (c[0][1] * c[1][2] - c[0][2] * c[1][1]) / d;
            inverse_[k][1][0] = (c[1][2] * c[2][0] - c[1][0] * c[2][2]) / d;
            inverse_[k][1][1] = (c[0][0] * c[2][2] - c[0][2] * c[2][0]) / d;
            inverse_[k][1][2] = (c[0][2] * c[1][0] - c[0][0] * c[1][2]) / d;
            inverse_[k][2][0] = (c[1][0] * c[2][1] - c[1][1] * c[2][0]) / d;
            inverse_[k][2][1] = (c[0][1] * c[2][0] - c[0][0] * c[2][1]) / d;
            inverse_[k][2][2] = (c[0][0] * c[1][1] - c[0][1] * c[1][0]) / d;
            logSpread_[k] = 0.5 * std::log(d);
        }
        for (int k = 0; k < kClusters; ++k) weight_[k] = total > 0 ? weight_[k] / total : 0;
    }
    // How badly a color fits the whole description (the larger, the worse).
    double misfit(const std::array<float, 3>& color) const {
        double sum = 0;
        for (int k = 0; k < kClusters; ++k) {
            if (weight_[k] > 0) sum += weight_[k] * std::exp(fitOf(color, k));
        }
        return sum > 1e-300 ? -std::log(sum) : 690.0;
    }

private:
    double fitOf(const std::array<float, 3>& color, int k) const {
        if (weight_[k] <= 0) return -1e300;
        const double d[3] = {color[0] - mean_[k][0], color[1] - mean_[k][1], color[2] - mean_[k][2]};
        double q = 0;
        for (int a = 0; a < 3; ++a) {
            for (int b = 0; b < 3; ++b) q += d[a] * inverse_[k][a][b] * d[b];
        }
        return -0.5 * q - logSpread_[k];
    }
    double weight_[kClusters] = {0, 0, 0, 0};
    double mean_[kClusters][3] = {};
    double inverse_[kClusters][3][3] = {};
    double logSpread_[kClusters] = {0, 0, 0, 0};
};

}  // namespace outline_detail

// An estimate of the outline of a thing that is part of the scene's picture, from the picture and the
// thing's place alone, by the method known as GrabCut (Rother, Kolmogorov and Blake, 2004).
//
// The place the game gives is only where a click counts: the thing itself often reaches past it, so a
// wider area about the place is searched. To begin with, what is inside the place is supposed to be the
// thing and the rest of the searched area its surroundings, of which only the rim is taken as certain.
// Then, a few times over: the colors of each side are described as a few clusters; every cell is scored
// by how well its color fits each description; and the cells are divided again by the least cut through
// a network in which a cell is tied to each side by its score and to its neighbors the more strongly the
// more alike they are, so that the division runs where the picture changes. The solid piece that lies
// most within the place is the thing, with its hollows filled. A large area is worked on a coarser grid.
//
// The confidence says how far that piece looks like one thing about the place: it covers a fair share of
// the place, is not mostly outside it, is not far larger than it, does not run out to the rim of the
// searched area, and its edge follows real edges of the picture.
Outline estimateOutline(const Surface& picture, const Rect& placeAsked, bool close) {
    using namespace outline_detail;
    Outline out;
    const Rect place = placeAsked.clipped(picture.bounds());
    if (place.width() < 12 || place.height() < 12) return out;
    // (close: a second way of looking, for when the first took in the surroundings. Only a narrow band about the
    // place is searched, so that what is certain to be surroundings is sampled right beside the thing.)
    const int32_t margin = close ? 8 : std::clamp(std::min(place.width(), place.height()) * 2 / 5, 10, 60);
    const Rect search = Rect{place.left - margin, place.top - margin, place.right + margin, place.bottom + margin}.clipped(picture.bounds());
    int32_t step = 1;
    while ((search.width() / step) * (search.height() / step) > 48000) ++step;
    const int32_t w = search.width() / step, h = search.height() / step;
    if (w < 8 || h < 8) return out;
    const size_t cells = size_t(w) * size_t(h);
    std::vector<std::array<float, 3>> color(cells);
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            const uint32_t p = picture.pixels[size_t(search.top + y * step + step / 2) * picture.width + search.left + x * step + step / 2];
            color[size_t(y) * w + x] = {float(p & 0xFF), float((p >> 8) & 0xFF), float((p >> 16) & 0xFF)};
        }
    }
    // The place, in cells; the rim of the searched area is surroundings for certain.
    const Rect placeCells{(place.left - search.left) / step, (place.top - search.top) / step, (place.right - search.left + step - 1) / step,
                          (place.bottom - search.top + step - 1) / step};
    std::vector<uint8_t> thing(cells), other(cells), certain(cells), cluster(cells, 0);
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            const size_t at = size_t(y) * w + x;
            certain[at] = x < 2 || y < 2 || x >= w - 2 || y >= h - 2 ? 1 : 0;
            thing[at] = !certain[at] && placeCells.contains(x, y) ? 1 : 0;
        }
    }
    // How alike neighbors are, set against how much neighbors differ on the whole.
    const auto apart = [&](size_t a, size_t b) {
        double d = 0;
        for (size_t c = 0; c < 3; ++c) d += double(color[a][c] - color[b][c]) * (color[a][c] - color[b][c]);
        return d;
    };
    double apartSum = 0;
    size_t pairs = 0;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            const size_t at = size_t(y) * w + x;
            if (x + 1 < w) {
                apartSum += apart(at, at + 1);
                ++pairs;
            }
            if (y + 1 < h) {
                apartSum += apart(at, at + size_t(w));
                ++pairs;
            }
        }
    }
    const double beta = apartSum > 0 ? 1.0 / (2.0 * apartSum / double(pairs)) : 0;
    // (The pull between neighbors is kept weak: a strong one bridges narrow gaps, such as the wall showing
    // between a ribbon and the shield beneath it.)
    const double kScale = 16, kNeighbor = 18;
    ColorModel ofThing, ofOther;
    for (int round = 0; round < 5; ++round) {
        size_t things = 0;
        for (size_t i = 0; i < cells; ++i) {
            other[i] = thing[i] ? 0 : 1;
            things += thing[i];
        }
        if (things < 12 || cells - things < 12) return out;
        ofThing.fit(color, thing, cluster, round == 0);
        ofOther.fit(color, other, cluster, round == 0);
        Cut cut{int(cells)};
        for (int32_t y = 0; y < h; ++y) {
            for (int32_t x = 0; x < w; ++x) {
                const size_t at = size_t(y) * w + x;
                if (certain[at]) {
                    cut.ends(int(at), 0, 1 << 24);
                } else {
                    // Tied to the thing's side by how badly it fits the surroundings, and the other way about.
                    cut.ends(int(at), int32_t(std::min(ofOther.misfit(color[at]), 600.0) * kScale), int32_t(std::min(ofThing.misfit(color[at]), 600.0) * kScale));
                }
                if (x + 1 < w) cut.tie(int(at), int(at + 1), int32_t(kNeighbor * kScale * std::exp(-beta * apart(at, at + 1))));
                if (y + 1 < h) cut.tie(int(at), int(at + size_t(w)), int32_t(kNeighbor * kScale * std::exp(-beta * apart(at, at + size_t(w)))));
            }
        }
        cut.run();
        size_t changed = 0;
        for (size_t i = 0; i < cells; ++i) {
            const uint8_t now = !certain[i] && cut.withSource(int(i)) ? 1 : 0;
            changed += now != thing[i];
            thing[i] = now;
        }
        if (changed * 200 < cells) break;  // it has settled
    }
    Mask m(Rect{0, 0, w, h});
    m.at = thing;
    size_t everything = 0;  // all that was found within the place
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) everything += m.get(x, y) && placeCells.contains(x, y) ? 1 : 0;
    }
    size_t size = 0;
    Mask one = m;
    size_t inPlace = keepPieceMostIn(one, placeCells, size);
    if (size < 12 || inPlace == 0) return out;
    // How much of all that was found within the place the one piece is. Where it is not most of it, the thing is
    // in several pieces (the segments of a lever, the panels of a door, things on a shelf): the pieces that lie
    // mostly within the place are taken together, and their hull is the thing.
    float whole = everything ? float(inPlace) / float(everything) : 0;
    if (whole < 0.85f) {
        const size_t kept = keepPiecesWithin(m, placeCells, std::max<size_t>(inPlace / 10, 4));
        whole = everything ? float(kept) / float(everything) : 0;
        fillHull(m);
        size = m.count();
        inPlace = 0;
        for (int32_t y = 0; y < h; ++y) {
            for (int32_t x = 0; x < w; ++x) inPlace += m.get(x, y) && placeCells.contains(x, y) ? 1 : 0;
        }
        if (size < 12 || inPlace == 0) return out;
    } else {
        m = one;
    }
    const size_t unfilled = size;
    fillHoles(m);
    size = m.count();
    // A thing that is very nearly without dents (it fills nine tenths of its own hull) is taken without them:
    // a dent in such a shape is more often a part of the thing that was missed (a spoon lying on a plate) than
    // a true hollow. A shape with real hollows (a crest under its ribbon) fills less of its hull and is left be.
    {
        Mask filled = m;
        fillHull(filled);
        const size_t hullSize = filled.count();
        if (hullSize > size && double(size) >= 0.9 * double(hullSize)) {
            m = filled;
            size = hullSize;
            inPlace = 0;
            for (int32_t yy = 0; yy < h; ++yy) {
                for (int32_t xx = 0; xx < w; ++xx) inPlace += m.get(xx, yy) && placeCells.contains(xx, yy) ? 1 : 0;
            }
        }
    }
    const float solid = float(unfilled) / float(size);
    size_t rim = 0, rimSet = 0;
    for (int32_t x = 2; x < w - 2; ++x) {
        rim += 2;
        rimSet += (m.get(x, 2) ? 1 : 0) + (m.get(x, h - 3) ? 1 : 0);
    }
    for (int32_t y = 3; y < h - 3; ++y) {
        rim += 2;
        rimSet += (m.get(2, y) ? 1 : 0) + (m.get(w - 3, y) ? 1 : 0);
    }
    const float along = rim ? float(rimSet) / float(rim) : 0;
    double edgeApart = 0, allApart = 0;
    size_t edgeCells = 0, allCells = 0;
    for (int32_t y = 1; y + 1 < h; ++y) {
        for (int32_t x = 1; x + 1 < w; ++x) {
            const size_t at = size_t(y) * w + x;
            const double a = std::sqrt(apart(at - 1, at + 1)) + std::sqrt(apart(at - size_t(w), at + size_t(w)));
            allApart += a;
            ++allCells;
            if (m.get(x, y) && !(m.get(x - 1, y) && m.get(x + 1, y) && m.get(x, y - 1) && m.get(x, y + 1))) {
                edgeApart += a;
                ++edgeCells;
            }
        }
    }
    const float sharper = edgeCells && allCells && allApart > 0 ? float((edgeApart / edgeCells) / (allApart / allCells)) : 0;
    const float placeArea = float(placeCells.width()) * float(placeCells.height());
    const float covers = float(inPlace) / placeArea;
    const float outside = float(size - std::min(size, inPlace)) / float(size);
    const float larger = float(size) / placeArea;
    // (Tuned on examples judged by eye. A thin thing, a lever say, covers little of its place: that
    // is allowed where its edge is very sharp and it runs the length of its place. Running out to the rim of the searched area is the mark of the
    // surroundings having been taken in with the thing, and counts strongly. A piece that is only part of what
    // was found within the place is a fragment. Sharpness at the edge adds a little, and is not required.)
    // (Anything of the thing outside its place beyond a ribbon's worth, or any reach
    // to the rim, is taken as bleed into the surroundings.)
    // (A thin thing is one that runs the length of its place, along the place's longer side: a piece covering
    // little of its place and reaching only partway along it is a fragment, such as the highlight on one segment of
    // a lever, and is not trusted however sharp its edge. A piece covering under about a fifth of its place is
    // most often such a fragment too.)
    int32_t top = h, bottom = -1, left = w, right = -1;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            if (!m.get(x, y) || !placeCells.contains(x, y)) continue;
            top = std::min(top, y);
            bottom = std::max(bottom, y);
            left = std::min(left, x);
            right = std::max(right, x);
        }
    }
    const float spans = bottom < top ? 0.0f
                        : placeCells.height() >= placeCells.width() ? float(bottom - top + 1) / float(placeCells.height())
                                                                    : float(right - left + 1) / float(placeCells.width());
    const float coversEnough = sharper >= 2.0f && whole >= 0.8f && spans >= 0.8f ? ramp(covers, 0.05f, 0.1f) : ramp(covers, 0.1f, 0.32f);
    const float confidence = std::min({coversEnough, 1.0f - ramp(outside, 0.12f, 0.28f), 1.0f - ramp(larger, 1.8f, 3.0f), 1.0f - ramp(along, 0.01f, 0.06f),
                                       ramp(whole, 0.6f, 0.85f)}) *
                             (0.7f + 0.3f * ramp(sharper, 0.8f, 1.6f));
    out.points = trace(m, 160);
    if (out.points.size() < 4) {
        out.points.clear();
        return out;
    }
    // From cells back to the picture's own measure.
    for (auto& p : out.points) {
        p.first = search.left + p.first * step + step / 2;
        p.second = search.top + p.second * step + step / 2;
    }
    out.how = Outline::How::Estimated;
    out.confidence = confidence;
    out.alongEdge = along;
    // How much of its own hull the piece fills, and how much of it lies beyond the place widened by
    // what a target may reach.
    Mask hulled = m;
    fillHull(hulled);
    const float convex = float(size) / float(std::max<size_t>(hulled.count(), 1));
    const int32_t reach = std::clamp(std::min(place.width(), place.height()) * 3 / 10, 8, 36) / step;
    const Rect allowed{placeCells.left - reach, placeCells.top - reach, placeCells.right + reach, placeCells.bottom + reach};
    size_t past = 0;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) past += m.get(x, y) && !allowed.contains(x, y) ? 1 : 0;
    }
    const float beyond = float(past) / float(size);
    out.measures = {covers, outside, larger, along, sharper, whole, solid, convex, beyond};
    return out;
}

}  // namespace krol::game
