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

std::vector<GridPoint> TownMapEngine::buildingDoorCells(
    const registry::TownBuildingDefinition& building) {
    std::vector<GridPoint> cells;
    const auto add = [&cells](int x, int y) {
        const GridPoint point{x, y};
        if (std::find(cells.begin(), cells.end(), point) == cells.end())
            cells.push_back(point);
    };
    const int gx = building.gridX;
    const int gy = building.gridY;
    const int gw = std::max(1, building.width);
    const int gh = std::max(1, building.height);
    const int midX = gx + gw / 2;
    const int midY = gy + gh / 2;
    // South face first, midpoint outward (painted door is the south midpoint).
    // Outward steps stay within the footprint's x-range so corner (diagonal)
    // cells are never emitted.
    for (int d = 0; d < gw; ++d) {
        if (midX - d >= gx) add(midX - d, gy + gh);
        if (d > 0 && midX + d < gx + gw) add(midX + d, gy + gh);
    }
    add(gx + gw, midY); // east midpoint
    add(gx - 1, midY);  // west midpoint
    for (int d = 0; d < gw; ++d) {
        if (midX - d >= gx) add(midX - d, gy - 1);
        if (d > 0 && midX + d < gx + gw) add(midX + d, gy - 1);
    }
    // Remaining orthogonal perimeter cells (never diagonal corners).
    for (int x = gx; x < gx + gw; ++x) {
        add(x, gy - 1);
        add(x, gy + gh);
    }
    for (int y = gy; y < gy + gh; ++y) {
        add(gx - 1, y);
        add(gx + gw, y);
    }
    return cells;
}

bool TownMapEngine::isDoorCell(const registry::TownBuildingDefinition& building,
                               int x, int y) {
    const std::vector<GridPoint> cells = buildingDoorCells(building);
    return std::find(cells.begin(), cells.end(), GridPoint{x, y}) != cells.end();
}

bool TownMapEngine::doorApproach(const registry::TownDefinition& town,
                                 const registry::TownBuildingDefinition& building,
                                 int& x, int& y) {
    for (const auto& cell : buildingDoorCells(building)) {
        if (!walkable(town, cell.x, cell.y)) continue;
        x = cell.x;
        y = cell.y;
        return true;
    }
    return false;
}

GridPoint TownMapEngine::townSpawnCell(const registry::TownDefinition& town) {
    // Prefer a street/gate cell orthogonally adjacent to the plaza, south
    // side first (scan plaza perimeter neighbors in canonical side order).
    std::vector<GridPoint> plazaCells;
    for (const auto& cell : town.mapCells)
        if (cell.kind == "plaza") plazaCells.push_back({cell.gridX, cell.gridY});
    if (!plazaCells.empty()) {
        int minX = town.mapWidth, maxX = -1, minY = town.mapHeight, maxY = -1;
        for (const auto& cell : plazaCells) {
            minX = std::min(minX, cell.x);
            maxX = std::max(maxX, cell.x);
            minY = std::min(minY, cell.y);
            maxY = std::max(maxY, cell.y);
        }
        const auto streetAt = [&town](int x, int y) {
            const auto* cell = cellAt(town, x, y);
            return cell != nullptr &&
                (cell->kind == "street" || cell->kind == "gate");
        };
        for (int x = minX; x <= maxX; ++x)
            if (streetAt(x, maxY + 1)) return {x, maxY + 1};
        for (int y = minY; y <= maxY; ++y) {
            if (streetAt(minX - 1, y)) return {minX - 1, y};
            if (streetAt(maxX + 1, y)) return {maxX + 1, y};
        }
        for (int x = minX; x <= maxX; ++x)
            if (streetAt(x, minY - 1)) return {x, minY - 1};
        return plazaCells.front();
    }
    for (const auto& cell : town.mapCells)
        if (walkable(town, cell.gridX, cell.gridY))
            return {cell.gridX, cell.gridY};
    return {0, 0};
}

GridPoint TownMapEngine::nearestWalkableCell(const registry::TownDefinition& town,
                                             int x, int y) {
    if (walkable(town, x, y)) return {x, y};
    const int cx = std::clamp(x, 0, std::max(0, town.mapWidth - 1));
    const int cy = std::clamp(y, 0, std::max(0, town.mapHeight - 1));
    const int maxRadius = std::max(town.mapWidth, town.mapHeight);
    for (int radius = 1; radius <= maxRadius; ++radius) {
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = -radius; dx <= radius; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != radius) continue;
                if (walkable(town, cx + dx, cy + dy)) return {cx + dx, cy + dy};
            }
        }
    }
    return townSpawnCell(town);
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
