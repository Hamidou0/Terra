#include "TownMapEngine.h"

#include <algorithm>
#include <queue>
#include <vector>

namespace terra::systems {

const registry::TownMapCellDefinition* TownMapEngine::cellAt(
    const registry::TownDefinition& town, int x, int y) {
    for (const auto& cell : town.mapCells)
        if (cell.gridX == x && cell.gridY == y) return &cell;
    return nullptr;
}

bool TownMapEngine::inBounds(const registry::TownDefinition& town, int x, int y) {
    return x >= 0 && y >= 0 && x < town.mapWidth && y < town.mapHeight;
}

std::string TownMapEngine::buildingAt(const registry::TownDefinition& town, int x, int y) {
    const auto* cell = cellAt(town, x, y);
    return cell ? cell->buildingId : std::string{};
}

bool TownMapEngine::walkable(const registry::TownDefinition& town, int x, int y) {
    if (!inBounds(town, x, y)) return false;
    const auto* cell = cellAt(town, x, y);
    if (!cell) return true; // unlisted open ground
    return cell->kind != "water" && cell->kind != "building";
}

bool TownMapEngine::walkingPath(const registry::TownDefinition& town,
                                int fromX, int fromY, int toX, int toY,
                                std::vector<GridPoint>& path) {
    path.clear();
    if (!walkable(town, fromX, fromY) || !walkable(town, toX, toY)) return false;
    if (!inBounds(town, fromX, fromY) || !inBounds(town, toX, toY)) return false;
    const int height = std::max(1, town.mapHeight);
    const auto index = [&town, height](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(town.mapWidth) +
               static_cast<std::size_t>(x);
    };
    // Breadth-first search over the four-neighbour street grid, keeping the
    // parent of each visited cell so the route can be reconstructed.
    std::vector<int> parent(static_cast<std::size_t>(town.mapWidth) *
                                static_cast<std::size_t>(height),
                            -1);
    std::vector<char> seen(parent.size(), 0);
    std::queue<std::pair<int, int>> frontier;
    const std::size_t start = index(fromX, fromY);
    const std::size_t target = index(toX, toY);
    seen[start] = 1;
    frontier.emplace(fromX, fromY);
    static constexpr int dx[] = {1, -1, 0, 0};
    static constexpr int dy[] = {0, 0, 1, -1};
    while (!frontier.empty()) {
        const auto [x, y] = frontier.front();
        frontier.pop();
        if (x == toX && y == toY) break;
        for (int direction = 0; direction < 4; ++direction) {
            const int nx = x + dx[direction];
            const int ny = y + dy[direction];
            if (!walkable(town, nx, ny)) continue;
            const std::size_t next = index(nx, ny);
            if (seen[next]) continue;
            seen[next] = 1;
            parent[next] = static_cast<int>(index(x, y));
            frontier.emplace(nx, ny);
        }
    }
    if (!seen[target]) return false;
    // Reconstruct backwards from the target, then reverse into travel order.
    std::vector<GridPoint> reversed;
    int cursor = static_cast<int>(target);
    while (cursor != static_cast<int>(start)) {
        reversed.push_back({cursor % town.mapWidth, cursor / town.mapWidth});
        cursor = parent[static_cast<std::size_t>(cursor)];
        if (cursor < 0) return false;
    }
    reversed.push_back({fromX, fromY});
    path.assign(reversed.rbegin(), reversed.rend());
    return true;
}

int TownMapEngine::walkingMinutes(const registry::TownDefinition& town,
                                  int fromX, int fromY, int toX, int toY) {
    std::vector<GridPoint> path;
    if (!walkingPath(town, fromX, fromY, toX, toY, path)) return -1;
    return static_cast<int>(path.size()) - 1;
}

const registry::TownBuildingDefinition* TownMapEngine::building(
    const registry::TownDefinition& town, const std::string& buildingId) {
    for (const auto& building : town.buildings)
        if (building.id == buildingId) return &building;
    return nullptr;
}

bool TownMapEngine::doorApproach(const registry::TownDefinition& town,
                                 const registry::TownBuildingDefinition& building,
                                 int& x, int& y) {
    for (int gy = building.gridY - 1; gy <= building.gridY + building.height; ++gy) {
        for (int gx = building.gridX - 1; gx <= building.gridX + building.width; ++gx) {
            const bool edge = gx == building.gridX - 1 ||
                gx == building.gridX + building.width ||
                gy == building.gridY - 1 || gy == building.gridY + building.height;
            if (!edge) continue;
            if (!walkable(town, gx, gy)) continue;
            x = gx;
            y = gy;
            return true;
        }
    }
    return false;
}

const registry::TownInteriorDefinition* TownMapEngine::interior(
    const registry::GameDataRegistry& data, const std::string& interiorId) {
    return data.interior(interiorId);
}

const registry::InteriorRoomDefinition* TownMapEngine::room(
    const registry::TownInteriorDefinition& interior, const std::string& roomId) {
    for (const auto& roomDef : interior.rooms)
        if (roomDef.id == roomId) return &roomDef;
    return nullptr;
}

core::TownSpaceState& TownMapEngine::space(core::GameState& state,
                                           const std::string& townId) {
    auto& entry = state.townSpace[townId];
    return entry;
}

const core::TownSpaceState& TownMapEngine::space(const core::GameState& state,
                                                 const std::string& townId) {
    static const core::TownSpaceState empty{};
    const auto found = state.townSpace.find(townId);
    return found == state.townSpace.end() ? empty : found->second;
}

} // namespace terra::systems
