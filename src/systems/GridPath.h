#pragma once

#include "systems/TownMapEngine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <deque>
#include <functional>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

namespace terra::systems {

// Shared 4-neighbor grid pathfinder. Unweighted mode is BFS; hazard-aware
// mode is Dijkstra with entry cost 1 + hazardPathPenalty * hazardIntensity.
template <typename WalkableFn, typename HazardFn>
bool findWeightedGridPath(int width, int height, GridPoint from, GridPoint to,
                          WalkableFn&& walkable, HazardFn&& hazardIntensityAt,
                          bool avoidHazards, double hazardPathPenalty,
                          std::vector<GridPoint>& path) {
    path.clear();
    if (width <= 0 || height <= 0 || from.x < 0 || from.y < 0 ||
        to.x < 0 || to.y < 0 || from.x >= width || to.x >= width ||
        from.y >= height || to.y >= height)
        return false;
    if (!walkable(from.x, from.y) || !walkable(to.x, to.y)) return false;
    if (from == to) {
        path.push_back(from);
        return true;
    }
    const auto indexOf = [width](int x, int y) { return y * width + x; };
    const std::size_t count = static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height);
    std::vector<int> parent(count, -1);
    std::vector<char> seen(count, 0);
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    const int fromIndex = indexOf(from.x, from.y);
    const int goalIndex = indexOf(to.x, to.y);
    if (!avoidHazards) {
        std::deque<GridPoint> queue;
        queue.push_back(from);
        seen[static_cast<std::size_t>(fromIndex)] = 1;
        while (!queue.empty()) {
            const GridPoint current = queue.front();
            queue.pop_front();
            if (current == to) break;
            for (int direction = 0; direction < 4; ++direction) {
                const int nx = current.x + dx[direction];
                const int ny = current.y + dy[direction];
                if (nx < 0 || ny < 0 || nx >= width || ny >= height ||
                    !walkable(nx, ny))
                    continue;
                const int index = indexOf(nx, ny);
                if (seen[static_cast<std::size_t>(index)]) continue;
                seen[static_cast<std::size_t>(index)] = 1;
                parent[static_cast<std::size_t>(index)] = indexOf(current.x, current.y);
                queue.push_back({nx, ny});
            }
        }
        if (!seen[static_cast<std::size_t>(goalIndex)]) return false;
    } else {
        const double infinity = std::numeric_limits<double>::infinity();
        std::vector<double> distance(count, infinity);
        using Entry = std::pair<double, int>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
        distance[static_cast<std::size_t>(fromIndex)] = 0.0;
        open.push({0.0, fromIndex});
        while (!open.empty()) {
            const auto [cost, currentIndex] = open.top();
            open.pop();
            if (cost > distance[static_cast<std::size_t>(currentIndex)] + 1.0e-12)
                continue;
            if (currentIndex == goalIndex) break;
            const GridPoint current{currentIndex % width, currentIndex / width};
            for (int direction = 0; direction < 4; ++direction) {
                const int nx = current.x + dx[direction];
                const int ny = current.y + dy[direction];
                if (nx < 0 || ny < 0 || nx >= width || ny >= height ||
                    !walkable(nx, ny))
                    continue;
                const int index = indexOf(nx, ny);
                const double stepCost = 1.0 + hazardPathPenalty *
                    std::max(0.0, hazardIntensityAt(nx, ny));
                const double candidate = cost + stepCost;
                if (candidate + 1.0e-12 >=
                    distance[static_cast<std::size_t>(index)])
                    continue;
                distance[static_cast<std::size_t>(index)] = candidate;
                parent[static_cast<std::size_t>(index)] = currentIndex;
                open.push({candidate, index});
            }
        }
        if (!std::isfinite(distance[static_cast<std::size_t>(goalIndex)]))
            return false;
    }
    GridPoint cursor = to;
    while (!(cursor == from)) {
        path.push_back(cursor);
        const int previous = parent[static_cast<std::size_t>(indexOf(cursor.x, cursor.y))];
        if (previous < 0) return false;
        cursor = {previous % width, previous / width};
    }
    path.push_back(from);
    std::reverse(path.begin(), path.end());
    return true;
}

} // namespace terra::systems
