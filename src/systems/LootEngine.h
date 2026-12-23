#pragma once

#include "core/GameState.h"
#include "registry/Definitions.h"
#include "registry/ItemRegistry.h"

#include <cstdint>
#include <random>
#include <string>
#include <unordered_map>

namespace terra::registry {
class GameDataRegistry;
}

namespace terra::systems {

class ItemCatalog;

// Deterministic loot generation and enemy construction from data profiles.
// Rolls are seeded by (table/profile id + day + context) so tests and reloads
// are stable, mirroring the town-pulse pattern.
class LootEngine {
public:
    static std::uint64_t seedFor(const std::string& key, long long day, unsigned salt);

    // Rolls a loot table into a pending pile. Explicit itemId rolls remain
    // pinned overrides. Category rolls select through ItemCatalog + the table /
    // container budget (tier, power band, currency, value cap, eligibility);
    // the legacy catalog-only fallback keeps exact-tier matching.
    static core::PendingLoot rollLoot(
        const registry::LootTableDefinition& table,
        const std::unordered_map<std::string, core::ItemDefinition>& catalog,
        const std::string& sourceName, const std::string& sourceKind,
        const std::string& townId, long long day, unsigned salt,
        const ItemCatalog* itemCatalog = nullptr,
        const registry::GameDataRegistry* data = nullptr,
        const std::string& containerProfileId = {},
        int lockLevel = 0, int qualityBonus = 0);
};

} // namespace terra::systems
