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

int TownMapEngine::walkingMinutes(const registry::TownDefinition& town,
                                  int fromX, int fromY, int toX, int toY) {
    if (!walkable(town, fromX, fromY) || !walkable(town, toX, toY)) return -1;
    // Breadth-first search over the four-neighbour street grid.
    std::vector<int> distance(static_cast<std::size_t>(town.mapWidth) *
                                 static_cast<std::size_t>(std::max(1, town.mapHeight)),
                             -1);
    const auto index = [&town](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(town.mapWidth) +
               static_cast<std::size_t>(x);
    };
    std::queue<std::pair<int, int>> frontier;
    distance[index(fromX, fromY)] = 0;
    frontier.emplace(fromX, fromY);
    static constexpr int dx[] = {1, -1, 0, 0};
    static constexpr int dy[] = {0, 0, 1, -1};
    while (!frontier.empty()) {
        const auto [x, y] = frontier.front();
        frontier.pop();
        if (x == toX && y == toY) return distance[index(x, y)];
        for (int direction = 0; direction < 4; ++direction) {
            const int nx = x + dx[direction];
            const int ny = y + dy[direction];
            if (!walkable(town, nx, ny)) continue;
            if (distance[index(nx, ny)] >= 0) continue;
            distance[index(nx, ny)] = distance[index(x, y)] + 1;
            frontier.emplace(nx, ny);
        }
    }
    return -1;
}

int TownMapEngine::walkTo(core::TownSpaceState& space,
                          const registry::TownDefinition& town,
                          int x, int y, std::string& message) {
    const int minutes = walkingMinutes(town, space.playerGridX, space.playerGridY, x, y);
    if (minutes < 0) {
        message = "There is no open path to that spot.";
        return 0;
    }
    space.playerGridX = x;
    space.playerGridY = y;
    message = minutes == 0 ? "You are already there."
                          : "You cross town (" + std::to_string(minutes) + " minutes).";
    return minutes;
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
