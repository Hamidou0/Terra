#pragma once

#include "config/BalanceConfig.h"
#include "registry/Definitions.h"
#include "registry/GameDataRegistry.h"
#include "systems/ItemCatalog.h"
#include "core/GameState.h"

#include <string>
#include <vector>

namespace terra::systems {

// Dynamic environmental context applied on top of the stable location/biome
// pool selection. Default-initialized contexts are neutral (multiplier 1.0).
struct GatherEnvironment {
    std::string weather;
    std::string season;
    long long day{0};
    double harvestPressure{0.0};
    double divineSense{0.0};
    double toolTier{0.0};
    bool allowHidden{false};
};

// Resolves biome/location gathering resource pools through the shared
// ItemCatalog while preserving explicit authored resource lists as local
// specialties. Environment tier is derived from ambient Qi and clamped by the
// parent town tier's material cap; band/tier/value/category gates come from
// each pool definition.
class GatheringResolver {
public:
    static int tierCapForQi(double ambientQi,
                            const config::BalanceConfig* balance = nullptr);
    static std::string biomeIdForLocation(
        const registry::LocationDefinition& location,
        const registry::GameDataRegistry& data);
    static std::vector<std::string> environmentTags(
        const registry::GameDataRegistry& data,
        const registry::BiomeDefinition* biome,
        const registry::LocationDefinition* location,
        const std::string& requestedLayer);
    static std::vector<registry::ResourceNodeDefinition> resourcesForLocation(
        const registry::LocationDefinition& location,
        const registry::GameDataRegistry& data,
        const ItemCatalog& catalog,
        const config::BalanceConfig* balance = nullptr,
        const GatherEnvironment* environment = nullptr);
    static std::vector<registry::ResourceNodeDefinition> resourcesForBiome(
        const registry::BiomeDefinition& biome,
        const registry::GameDataRegistry& data,
        const ItemCatalog& catalog,
        const std::string& areaId,
        const std::string& layer,
        const std::string& townId = {},
        const config::BalanceConfig* balance = nullptr,
        const GatherEnvironment* environment = nullptr);
    static std::string seasonNameForDay(long long day);
    // Persisted over-harvest pressure, keyed "areaId|nodeId".
    static double pressureFor(const core::GameState& state, const std::string& areaId,
                              const std::string& nodeId);
    static void recordHarvest(core::GameState& state, const std::string& areaId,
                              const std::string& nodeId, double amount = 1.0);
    static void advanceDay(core::GameState& state);
};

} // namespace terra::systems
