#pragma once

#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "systems/PlaceLayout.h"

#include <string>
#include <vector>

namespace terra::systems {

// GridPoint is defined in PlaceLayout.h and re-exported here so existing
// includes keep compiling.

// Pure town-space queries and movement over the schematic in-town grid.
// No rendering types appear here: the UI draws from these results.
class TownMapEngine {
public:
    static const registry::TownMapCellDefinition* cellAt(
        const registry::TownDefinition& town, int x, int y);
    static std::string buildingAt(const registry::TownDefinition& town, int x, int y);
    static bool inBounds(const registry::TownDefinition& town, int x, int y);
    static bool walkable(const registry::TownDefinition& town, int x, int y);
    // Shortest walk in grid cells (Manhattan on open streets); -1 if blocked.
    static int walkingMinutes(const registry::TownDefinition& town,
                              int fromX, int fromY, int toX, int toY);
    // Shortest cell chain including the start cell; false if unreachable.
    static bool walkingPath(const registry::TownDefinition& town,
                            int fromX, int fromY, int toX, int toY,
                            std::vector<GridPoint>& path);
    static const registry::TownBuildingDefinition* building(
        const registry::TownDefinition& town, const std::string& buildingId);
    // First walkable street cell adjacent to a building's footprint.
    static bool doorApproach(const registry::TownDefinition& town,
                             const registry::TownBuildingDefinition& building,
                             int& x, int& y);
    // Canonical orthogonal door cells in preference order: south midpoint
    // first (matching the painted door), then remaining south cells outward,
    // east/west midpoints, north midpoints, then all remaining orthogonal
    // perimeter cells. Diagonal corners are never door cells. Cells are not
    // bounds-filtered; callers check inBounds/walkable.
    static std::vector<GridPoint> buildingDoorCells(
        const registry::TownBuildingDefinition& building);
    static bool isDoorCell(const registry::TownBuildingDefinition& building,
                           int x, int y);
    // Deterministic spawn: street/gate cell orthogonally adjacent to the
    // plaza (south side preferred), else a plaza cell, else first walkable.
    static GridPoint townSpawnCell(const registry::TownDefinition& town);
    // Nearest walkable in-bounds cell to (x, y) by expanding Chebyshev rings;
    // (x, y) itself when walkable; spawn cell when nothing is walkable.
    static GridPoint nearestWalkableCell(const registry::TownDefinition& town,
                                         int x, int y);
    static const registry::TownInteriorDefinition* interior(
        const registry::GameDataRegistry& data, const std::string& interiorId);
    static const registry::InteriorRoomDefinition* room(
        const registry::TownInteriorDefinition& interior, const std::string& roomId);
    // Per-town persisted space state, created on demand.
    static core::TownSpaceState& space(core::GameState& state, const std::string& townId);
    static const core::TownSpaceState& space(const core::GameState& state,
                                             const std::string& townId);
};

} // namespace terra::systems
