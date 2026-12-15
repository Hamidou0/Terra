#include "PlaceLayout.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <tuple>

namespace terra::systems {
namespace {

std::uint64_t splitmix64(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

float smoothstep(float t) { return t * t * (3.0f - 2.0f * t); }

} // namespace

LayoutGrid::LayoutGrid(int w, int h)
    : width(w), height(h),
      flags(static_cast<std::size_t>(std::max(0, w * h)), 0),
      buildingSlot(static_cast<std::size_t>(std::max(0, w * h)), -1) {}

std::uint16_t LayoutGrid::at(int x, int y) const {
    if (!inBounds(x, y)) return 0;
    return flags[static_cast<std::size_t>(index(x, y))];
}

void LayoutGrid::addFlags(int x, int y, std::uint16_t mask) {
    if (inBounds(x, y)) flags[static_cast<std::size_t>(index(x, y))] |= mask;
}

void LayoutGrid::clearFlags(int x, int y, std::uint16_t mask) {
    if (inBounds(x, y)) flags[static_cast<std::size_t>(index(x, y))] &=
        static_cast<std::uint16_t>(~mask);
}

void LayoutGrid::addFlags(const LayoutRect& rect, std::uint16_t mask) {
    for (int y = rect.y; y < rect.y + rect.h; ++y)
        for (int x = rect.x; x < rect.x + rect.w; ++x)
            addFlags(x, y, mask);
}

void LayoutGrid::stampBuilding(const LayoutRect& rect, int slot) {
    for (int y = rect.y; y < rect.y + rect.h; ++y) {
        for (int x = rect.x; x < rect.x + rect.w; ++x) {
            if (!inBounds(x, y)) continue;
            const std::size_t i = static_cast<std::size_t>(index(x, y));
            flags[i] |= layoutFlag(LayoutFlag::Building);
            buildingSlot[i] = slot;
        }
    }
}

std::uint64_t stableSeed(std::string_view text, std::uint64_t salt) {
    std::uint64_t hash = 1469598103934665603ull;
    for (const unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return splitmix64(hash ^ (salt * 0x9E3779B97F4A7C15ull));
}

void shuffleIndices(std::vector<int>& indices, core::SeededRng& rng) {
    for (int i = static_cast<int>(indices.size()) - 1; i > 0; --i) {
        const int j = rng.rangeInt(0, i);
        std::swap(indices[static_cast<std::size_t>(i)],
                  indices[static_cast<std::size_t>(j)]);
    }
}

int rectCellGap(const LayoutRect& a, const LayoutRect& b) {
    const int dx = std::max({0, b.x - (a.x + a.w), a.x - (b.x + b.w)});
    const int dy = std::max({0, b.y - (a.y + a.h), a.y - (b.y + b.h)});
    const bool overlap = a.x < b.x + b.w && b.x < a.x + a.w &&
        a.y < b.y + b.h && b.y < a.y + a.h;
    if (overlap) return 0;
    return std::max(dx, dy) + 1;
}

bool rectInside(const LayoutGrid& grid, const LayoutRect& rect, int margin) {
    return rect.w > 0 && rect.h > 0 && rect.x >= margin && rect.y >= margin &&
        rect.x + rect.w <= grid.width - margin &&
        rect.y + rect.h <= grid.height - margin;
}

std::vector<int> distanceField(const LayoutGrid& grid, std::uint16_t sourceMask,
                               std::uint16_t blockedMask) {
    std::vector<int> dist(grid.flags.size(), -1);
    std::queue<int> frontier;
    for (int y = 0; y < grid.height; ++y) {
        for (int x = 0; x < grid.width; ++x) {
            if ((grid.at(x, y) & sourceMask) != 0) {
                const int i = grid.index(x, y);
                dist[static_cast<std::size_t>(i)] = 0;
                frontier.push(i);
            }
        }
    }
    static constexpr int dx[4] = {1, -1, 0, 0};
    static constexpr int dy[4] = {0, 0, 1, -1};
    while (!frontier.empty()) {
        const int current = frontier.front();
        frontier.pop();
        const int cx = current % grid.width;
        const int cy = current / grid.width;
        const int nextDist = dist[static_cast<std::size_t>(current)] + 1;
        for (int dir = 0; dir < 4; ++dir) {
            const int nx = cx + dx[dir];
            const int ny = cy + dy[dir];
            if (!grid.inBounds(nx, ny)) continue;
            const int ni = grid.index(nx, ny);
            if (dist[static_cast<std::size_t>(ni)] >= 0) continue;
            if ((grid.at(nx, ny) & blockedMask) != 0) continue;
            dist[static_cast<std::size_t>(ni)] = nextDist;
            frontier.push(ni);
        }
    }
    return dist;
}

bool bestRectPosition(const LayoutGrid& grid, int w, int h,
                      const std::function<bool(const LayoutRect&)>& legal,
                      const std::function<float(const LayoutRect&)>& cost,
                      LayoutRect& out) {
    bool found = false;
    float bestCost = 0.0f;
    for (int y = 0; y + h <= grid.height; ++y) {
        for (int x = 0; x + w <= grid.width; ++x) {
            const LayoutRect rect{x, y, w, h};
            if (!legal(rect)) continue;
            const float score = cost(rect);
            if (!found || score < bestCost) {
                found = true;
                bestCost = score;
                out = rect;
            }
        }
    }
    return found;
}

std::vector<std::pair<int, int>> minimumSpanningTree(
    const std::vector<GridPoint>& nodes) {
    std::vector<std::pair<int, int>> edges;
    const int n = static_cast<int>(nodes.size());
    if (n < 2) return edges;
    const auto weight = [&nodes](int a, int b) {
        return std::abs(nodes[static_cast<std::size_t>(a)].x -
                        nodes[static_cast<std::size_t>(b)].x) +
            std::abs(nodes[static_cast<std::size_t>(a)].y -
                     nodes[static_cast<std::size_t>(b)].y);
    };
    std::vector<char> used(static_cast<std::size_t>(n), 0);
    std::vector<int> best(static_cast<std::size_t>(n), 0);
    std::vector<int> parent(static_cast<std::size_t>(n), -1);
    for (int i = 0; i < n; ++i) {
        best[static_cast<std::size_t>(i)] = weight(0, i);
        parent[static_cast<std::size_t>(i)] = 0;
    }
    parent[0] = -1;
    used[0] = 1;
    for (int iter = 1; iter < n; ++iter) {
        int pick = -1;
        for (int i = 0; i < n; ++i) {
            if (used[static_cast<std::size_t>(i)] || parent[static_cast<std::size_t>(i)] < 0)
                continue;
            if (pick < 0 || best[static_cast<std::size_t>(i)] <
                                best[static_cast<std::size_t>(pick)] ||
                (best[static_cast<std::size_t>(i)] == best[static_cast<std::size_t>(pick)] &&
                 parent[static_cast<std::size_t>(i)] <
                     parent[static_cast<std::size_t>(pick)]))
                pick = i;
        }
        if (pick < 0) break;
        used[static_cast<std::size_t>(pick)] = 1;
        edges.emplace_back(parent[static_cast<std::size_t>(pick)], pick);
        for (int i = 0; i < n; ++i) {
            if (used[static_cast<std::size_t>(i)]) continue;
            const int w = weight(pick, i);
            if (w < best[static_cast<std::size_t>(i)]) {
                best[static_cast<std::size_t>(i)] = w;
                parent[static_cast<std::size_t>(i)] = pick;
            }
        }
    }
    return edges;
}

bool carvePath(const LayoutGrid& grid, GridPoint from, GridPoint to,
               std::uint16_t blockedMask, const PathCosts& costs,
               std::vector<GridPoint>& outPath) {
    outPath.clear();
    if (!grid.inBounds(from.x, from.y) || !grid.inBounds(to.x, to.y)) return false;
    const int w = grid.width;
    const int stateCount = w * grid.height * 5;
    const auto stateIndex = [w](int x, int y, int dir) {
        return (y * w + x) * 5 + dir;
    };
    std::vector<int> dist(static_cast<std::size_t>(stateCount), -1);
    std::vector<int> parent(static_cast<std::size_t>(stateCount), -1);
    using QueueItem = std::tuple<int, long long, int, int, int>; // f, counter, x, y, dir
    std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<QueueItem>> open;
    long long counter = 0;
    const int heuristicMin = std::min(costs.road, costs.filler);
    const auto heuristic = [&](int x, int y) {
        return (std::abs(x - to.x) + std::abs(y - to.y)) * heuristicMin;
    };
    const int startState = stateIndex(from.x, from.y, 4);
    dist[static_cast<std::size_t>(startState)] = 0;
    open.emplace(heuristic(from.x, from.y), counter++, from.x, from.y, 4);
    int goalState = -1;
    static constexpr int dx[4] = {1, 0, -1, 0}; // E, S, W, N
    static constexpr int dy[4] = {0, 1, 0, -1};
    while (!open.empty()) {
        const auto [f, _, x, y, dir] = open.top();
        (void)f;
        open.pop();
        const int state = stateIndex(x, y, dir);
        if (x == to.x && y == to.y) {
            goalState = state;
            break;
        }
        const int base = dist[static_cast<std::size_t>(state)];
        for (int nd = 0; nd < 4; ++nd) {
            const int nx = x + dx[nd];
            const int ny = y + dy[nd];
            if (!grid.inBounds(nx, ny)) continue;
            const bool endpoint = (nx == to.x && ny == to.y);
            if (!endpoint && (grid.at(nx, ny) & blockedMask) != 0) continue;
            int step = (grid.at(nx, ny) & kLayoutStreetMask) != 0 ? costs.road
                                                                    : costs.filler;
            if (dir != 4 && dir != nd) step += costs.bend;
            const int ns = stateIndex(nx, ny, nd);
            const int ndist = base + step;
            if (dist[static_cast<std::size_t>(ns)] >= 0 &&
                dist[static_cast<std::size_t>(ns)] <= ndist)
                continue;
            dist[static_cast<std::size_t>(ns)] = ndist;
            parent[static_cast<std::size_t>(ns)] = state;
            open.emplace(ndist + heuristic(nx, ny), counter++, nx, ny, nd);
        }
    }
    if (goalState < 0) return false;
    std::vector<GridPoint> reversed;
    for (int s = goalState; s >= 0; s = parent[static_cast<std::size_t>(s)]) {
        const int cell = s / 5;
        reversed.push_back({cell % w, cell / w});
        if (s == startState) break;
    }
    outPath.assign(reversed.rbegin(), reversed.rend());
    return !outPath.empty() && outPath.front() == from && outPath.back() == to;
}

std::vector<float> valueNoiseField(const LayoutGrid& grid, std::uint64_t seed,
                                   int latticeCell) {
    std::vector<float> field(grid.flags.size(), 0.0f);
    if (grid.width <= 0 || grid.height <= 0) return field;
    const int cell = std::max(1, latticeCell);
    const int latticeW = grid.width / cell + 2;
    const auto latticeValue = [&](int lx, int ly) {
        const std::uint64_t h = splitmix64(seed ^
            (static_cast<std::uint64_t>(lx) * 73856093ull) ^
            (static_cast<std::uint64_t>(ly) * 19349663ull));
        return static_cast<float>((h >> 11) & 0xffffffu) / 16777215.0f;
    };
    for (int y = 0; y < grid.height; ++y) {
        const float fy = static_cast<float>(y) / static_cast<float>(cell);
        const int ly0 = static_cast<int>(std::floor(fy));
        const float ty = smoothstep(fy - static_cast<float>(ly0));
        for (int x = 0; x < grid.width; ++x) {
            const float fx = static_cast<float>(x) / static_cast<float>(cell);
            const int lx0 = static_cast<int>(std::floor(fx));
            const float tx = smoothstep(fx - static_cast<float>(lx0));
            const float top = latticeValue(lx0, ly0) * (1.0f - tx) +
                latticeValue(lx0 + 1, ly0) * tx;
            const float bottom = latticeValue(lx0, ly0 + 1) * (1.0f - tx) +
                latticeValue(lx0 + 1, ly0 + 1) * tx;
            field[static_cast<std::size_t>(grid.index(x, y))] =
                top * (1.0f - ty) + bottom * ty;
        }
    }
    (void)latticeW;
    return field;
}

std::vector<char> reachableMask(const LayoutGrid& grid,
                                const std::vector<GridPoint>& seeds,
                                std::uint16_t blockedMask) {
    std::vector<char> seen(grid.flags.size(), 0);
    std::queue<int> frontier;
    for (const auto& seed : seeds) {
        if (!grid.inBounds(seed.x, seed.y)) continue;
        const int i = grid.index(seed.x, seed.y);
        if (!seen[static_cast<std::size_t>(i)]) {
            seen[static_cast<std::size_t>(i)] = 1;
            frontier.push(i);
        }
    }
    static constexpr int dx[4] = {1, -1, 0, 0};
    static constexpr int dy[4] = {0, 0, 1, -1};
    while (!frontier.empty()) {
        const int current = frontier.front();
        frontier.pop();
        const int cx = current % grid.width;
        const int cy = current / grid.width;
        for (int dir = 0; dir < 4; ++dir) {
            const int nx = cx + dx[dir];
            const int ny = cy + dy[dir];
            if (!grid.inBounds(nx, ny)) continue;
            if ((grid.at(nx, ny) & blockedMask) != 0) continue;
            const int ni = grid.index(nx, ny);
            if (seen[static_cast<std::size_t>(ni)]) continue;
            seen[static_cast<std::size_t>(ni)] = 1;
            frontier.push(ni);
        }
    }
    return seen;
}

} // namespace terra::systems
