#pragma once

#include "registry/GameDataRegistry.h"
#include "systems/PlaceLayout.h"

#include <string>
#include <vector>

namespace terra::systems {

// Days a killed wild beast stays tombstoned before respawning.
inline constexpr long long kWildBeastRespawnDays = 3;

// One real, attackable beast actor on a wilds/local map. Deterministic per
// place; only the kill tombstone is persisted (in GameState::wildBeastKills).
struct WildBeast {
    std::string actorId; // beast:<placeId>:<index>
    std::string placeId;
    std::string speciesId;
    std::string name;
    std::string kind; // prey | beast | spirit_beast
    std::string sprite;
    std::string profileId;
    std::string description;
    int tier{0};
    GridPoint cell;
    int packId{0};
    int packIndex{0};
    float aggression{0.0f};
    float fleeChance{0.0f};
};

class WildlifeEngine {
public:
    // Deterministic spawn: 1-2 packs (1-4 entities) on walkable,
    // entrance-reachable cells at least 3 cells from the entrance, avoiding
    // Prop/Anchor-flagged cells. `eligible` must already be filtered by
    // habitat/ambient/sprite/enemy availability by the caller.
    static std::vector<WildBeast> generate(
        const LayoutGrid& grid, GridPoint entrance, const std::string& placeId,
        const std::vector<const registry::AnimalDefinition*>& eligible,
        core::SeededRng& rng);
};

} // namespace terra::systems
