#pragma once

#include "core/GameState.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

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
    // Moves the player marker if the destination is reachable. Returns the
    // minutes spent (0 on failure) and fills message.
    static int walkTo(core::TownSpaceState& space, const registry::TownDefinition& town,
                      int x, int y, std::string& message);
    static const registry::TownBuildingDefinition* building(
        const registry::TownDefinition& town, const std::string& buildingId);
    // First walkable street cell adjacent to a building's footprint.
    static bool doorApproach(const registry::TownDefinition& town,
                             const registry::TownBuildingDefinition& building,
                             int& x, int& y);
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
