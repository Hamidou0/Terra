#include "GatheringResolver.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace terra::systems {
namespace {

bool listContains(const std::vector<std::string>& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

bool matchesTags(const registry::GatheringPoolDefinition& pool,
                 const std::vector<std::string>& tags) {
    for (const auto& tag : pool.tags)
        if (!listContains(tags, tag)) return false;
    if (!pool.anyTags.empty()) {
        bool any = false;
        for (const auto& tag : pool.anyTags) {
            if (listContains(tags, tag)) {
                any = true;
                break;
            }
        }
        if (!any) return false;
    }
    for (const auto& tag : pool.excludedTags)
        if (listContains(tags, tag)) return false;
    return true;
}

double unitHash(std::uint64_t hash) {
    return static_cast<double>(hash % 1000003ull) / 1000003.0;
}

int deterministicCount(const registry::GatheringPoolDefinition& pool,
                       std::uint64_t seed) {
    if (pool.maxItems <= pool.minItems) return pool.minItems;
    const int span = pool.maxItems - pool.minItems + 1;
    return pool.minItems + static_cast<int>(seed % static_cast<std::uint64_t>(span));
}

void appendPoolSelections(
        std::vector<registry::ResourceNodeDefinition>& out,
        const registry::GameDataRegistry& data,
        const ItemCatalog& catalog,
        const std::vector<std::string>& tags,
        const std::vector<std::string>& explicitPoolIds,
        int environmentTier,
        const std::string& seedContext,
        const registry::TownTierDefinition* townTier) {
    std::vector<const registry::GatheringPoolDefinition*> pools;
    if (!explicitPoolIds.empty()) {
        for (const auto& poolId : explicitPoolIds)
            if (const auto* pool = data.gatheringPool(poolId)) pools.push_back(pool);
    } else {
        for (const auto& pool : data.gatheringPools())
            if (matchesTags(pool, tags)) pools.push_back(&pool);
    }
    std::set<std::string> existing;
    for (const auto& entry : out) existing.insert(entry.itemId);
    for (const auto* pool : pools) {
        ItemPoolFilter filter;
        filter.tierMin = std::clamp(pool->tierMin, 0, 12);
        filter.tierMax = std::clamp(std::min(pool->tierMax, environmentTier), 0, 12);
        if (filter.tierMax < filter.tierMin) continue;
        filter.categories = pool->categories;
        filter.powerClasses = pool->powerClasses;
        // Natural gathering pools never yield prepared dishes.
        filter.excludedTags = {"prepared"};
        filter.minBand = pool->minBand;
        filter.maxBand = pool->maxBand;
        filter.bandWeights = pool->bandWeights;
        filter.maxNormalizedValue = pool->maxNormalizedValue;
        filter.goldPerSpiritStone = catalog.defaultGoldPerSpiritStone();
        filter.requireShopEligible = pool->requireShopEligible;
        filter.excludeUnique = pool->excludeUnique;
        filter.allowGenerated = pool->allowGenerated;
        filter.excludedIds = pool->excludedIds;
        if (townTier != nullptr) {
            if (townTier->spiritStoneAccess == "none")
                filter.currencies = {core::Currency::Gold};
            filter.commonBandTierCap =
                std::min(filter.commonBandTierCap, townTier->commonItemTierCap);
            filter.rareBandTierCap =
                std::min(filter.rareBandTierCap, townTier->rareItemTierCap);
            filter.materialTierCap =
                std::min(filter.materialTierCap, townTier->materialTierCap);
            if (townTier->rareItemTierCap <= 0 &&
                (filter.maxBand.empty() ||
                 powerBandRank(filter.maxBand) > powerBandRank("common")))
                filter.maxBand = "common";
        }
        const auto seed = ItemCatalog::stableHash(
            "gather|" + seedContext + "|" + pool->id + "|" +
            std::to_string(environmentTier));
        const int count = deterministicCount(*pool, ItemCatalog::stableHash(
            "gather-count|" + seedContext + "|" + pool->id));
        if (count <= 0) continue;
        for (const auto& itemId : pool->featuredIds)
            if (!existing.contains(itemId)) filter.guaranteedIds.push_back(itemId);
        for (const auto& itemId : existing) filter.excludedIds.push_back(itemId);
        std::vector<std::string> selected;
        try {
            selected = catalog.select(filter, count, seed);
        } catch (const std::exception&) {
            continue;
        }
        for (const auto& itemId : selected) {
            if (itemId.empty() || !existing.insert(itemId).second) continue;
            const auto itemIt = catalog.items().items().find(itemId);
            if (itemIt == catalog.items().items().end()) continue;
            registry::ResourceNodeDefinition resource;
            resource.itemId = itemId;
            resource.attribute = pool->attribute;
            resource.abundance = std::round((pool->minAbundance +
                unitHash(ItemCatalog::stableHash(seedContext + "|" + pool->id + "|" +
                    itemId)) * (pool->maxAbundance - pool->minAbundance)) * 100.0) / 100.0;
            resource.toolCategory = pool->toolCategory;
            resource.danger = pool->danger;
            resource.hive = itemId == "honey";
            out.push_back(std::move(resource));
        }
    }
}

void addBiomeTags(std::vector<std::string>& tags,
                  const registry::BiomeDefinition& biome,
                  const std::string& layer) {
    tags.push_back("biome:" + biome.id);
    if (!biome.family.empty()) tags.push_back("family:" + biome.family);
    tags.push_back("layer:" + (layer.empty() ? biome.layer : layer));
    if (!biome.attunement.empty()) tags.push_back("attunement:" + biome.attunement);
    if (biome.rare) tags.push_back("rare");
    if (biome.river) tags.push_back("river");
}

const registry::TownTierDefinition* townTierFor(
        const registry::GameDataRegistry& data, const std::string& townId) {
    if (townId.empty()) return nullptr;
    for (const auto& town : data.towns())
        if (town.id == townId) return data.townTier(town.tierId);
    return nullptr;
}

} // namespace

int GatheringResolver::tierCapForQi(double ambientQi,
                                    const config::BalanceConfig* balance) {
    const double tier1 = balance != nullptr ? balance->town.gatherTier1Ambient : 0.8;
    const double tier4 = balance != nullptr ? balance->town.gatherTier4Ambient : 2.0;
    if (ambientQi >= tier4) return 4;
    if (ambientQi >= tier1) return 1;
    return 0;
}

std::string GatheringResolver::biomeIdForLocation(
        const registry::LocationDefinition& location,
        const registry::GameDataRegistry& data) {
    std::string biomeId;
    if (location.kind == "forest") biomeId = "old_forest";
    else if (location.kind == "fields") biomeId = "river_meadow";
    else if (location.kind == "garden") biomeId = "river_meadow";
    else if (location.kind == "riverbank") biomeId = "river_meadow";
    else if (location.kind == "cliffside") biomeId = "stone_ridge";
    else if (location.kind == "peak") biomeId = "moonlit_summit";
    else if (location.kind == "spirit_spring") biomeId = "moonwell_glade";
    else biomeId = "river_meadow";
    if (data.biome(biomeId) == nullptr) {
        biomeId.clear();
        for (const auto& biome : data.biomes())
            if (biome.layer == "surface") { biomeId = biome.id; break; }
    }
    return biomeId;
}

std::vector<std::string> GatheringResolver::environmentTags(
        const registry::GameDataRegistry& data,
        const registry::BiomeDefinition* biome,
        const registry::LocationDefinition* location,
        const std::string& requestedLayer) {
    std::vector<std::string> tags;
    if (biome != nullptr) addBiomeTags(tags, *biome, requestedLayer);
    if (location != nullptr) {
        tags.push_back("location:" + location->id);
        if (!location->kind.empty()) tags.push_back("kind:" + location->kind);
        if (!location->townId.empty()) tags.push_back("town:" + location->townId);
    }
    (void)data;
    return tags;
}

std::vector<registry::ResourceNodeDefinition> GatheringResolver::resourcesForLocation(
        const registry::LocationDefinition& location,
        const registry::GameDataRegistry& data,
        const ItemCatalog& catalog,
        const config::BalanceConfig* balance) {
    std::vector<registry::ResourceNodeDefinition> result = location.resources;
    const std::string biomeId = biomeIdForLocation(location, data);
    const auto* biome = data.biome(biomeId);
    int environmentTier = tierCapForQi(location.ambientQi, balance);
    const auto* tier = townTierFor(data, location.townId);
    if (tier != nullptr)
        environmentTier = std::min(environmentTier, std::max(0, tier->materialTierCap));
    const auto tags = environmentTags(data, biome, &location, "surface");
    appendPoolSelections(result, data, catalog, tags, location.gatherPoolIds,
                         environmentTier, "loc|" + location.id + "|" + biomeId,
                         tier);
    return result;
}

std::vector<registry::ResourceNodeDefinition> GatheringResolver::resourcesForBiome(
        const registry::BiomeDefinition& biome,
        const registry::GameDataRegistry& data,
        const ItemCatalog& catalog,
        const std::string& areaId,
        const std::string& layer,
        const std::string& townId,
        const config::BalanceConfig* balance) {
    std::vector<registry::ResourceNodeDefinition> result;
    const std::string effectiveLayer = layer.empty() ? biome.layer : layer;
    int environmentTier = tierCapForQi(biome.qiMinimum, balance);
    const auto* tier = townTierFor(data, townId);
    if (tier != nullptr)
        environmentTier = std::min(environmentTier, std::max(0, tier->materialTierCap));
    auto tags = environmentTags(data, &biome, nullptr, effectiveLayer);
    if (!townId.empty()) tags.push_back("town:" + townId);
    appendPoolSelections(result, data, catalog, tags, biome.gatherPoolIds,
                         environmentTier, "biome|" + areaId + "|" + biome.id + "|" +
                             effectiveLayer, tier);
    return result;
}

} // namespace terra::systems
