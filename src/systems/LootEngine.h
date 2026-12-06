#pragma once

#include "core/GameState.h"
#include "registry/Definitions.h"
#include "registry/ItemRegistry.h"

#include <cstdint>
#include <random>
#include <string>
#include <unordered_map>

namespace terra::systems {

// Deterministic loot generation and enemy construction from data profiles.
// Rolls are seeded by (table/profile id + day + context) so tests and reloads
// are stable, mirroring the town-pulse pattern.
class LootEngine {
public:
    static std::uint64_t seedFor(const std::string& key, long long day, unsigned salt);

    // Rolls a loot table into a pending pile. Category rolls pick a seeded
    // item from the catalog matching category (and tier when >= 0), skipping
    // generated-unique and non-shop-eligible leftovers are still lootable;
    // unique items are excluded from category rolls entirely.
    static core::PendingLoot rollLoot(
        const registry::LootTableDefinition& table,
        const std::unordered_map<std::string, core::ItemDefinition>& catalog,
        const std::string& sourceName, const std::string& sourceKind,
        const std::string& townId, long long day, unsigned salt);
};

} // namespace terra::systems
