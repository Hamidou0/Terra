#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::registry {

// Log-ratio band thresholds. powerRatio = metric / baseline(powerClass, tier),
// powerLogRatio = ln(powerRatio). Bands:
//   bad: logRatio < badBelow
//   common: badBelow <= logRatio < rareFrom
//   rare: rareFrom <= logRatio < legendaryFrom
//   legendary: logRatio >= legendaryFrom
struct PowerBandThresholds {
    double badBelow{-0.2876820724517809};    // ln(0.75)
    double rareFrom{0.22314355131420976};    // ln(1.25)
    double legendaryFrom{0.5596157879354227}; // ln(1.75)
};

// Fixed reference baselines per power class/family and realm tier. Never
// derived from the live item catalog: adding items must not move any baseline.
struct ItemPowerScaleData {
    PowerBandThresholds thresholds;
    // key ("weapon", "weapon:sword", "armor", "technique:offense", ...) ->
    // baseline by tier. Entries shorter than the material tier count are
    // extended with the material itemPower curve.
    std::unordered_map<std::string, std::vector<double>> metricBaselines;
    // Per-tier-0 value baseline for value-classified categories; scaled by
    // MaterialTierDefinition::pricePower for higher tiers.
    std::unordered_map<std::string, double> valueBaselines;
    bool loaded{false};
};

// Actor/environment/shop quality budget. Bands apply on top of tier gates.
struct ItemBudgetDefinition {
    std::string id;
    int tierMin{0};
    int tierMax{12};
    // Weight per band; zero or absent excludes the band. When empty, every
    // band in [minBand, maxBand] has equal weight.
    std::unordered_map<std::string, double> bandWeights;
    std::string minBand; // inclusive; empty = bad
    std::string maxBand; // inclusive; empty = legendary
    // Value cap in normalized gold: item.value * pricePower(tier) *
    // (spirit stones ? goldPerSpiritStone : 1). 0 = uncapped.
    double maxNormalizedValue{0.0};
    std::vector<std::string> categories;    // allowed exact categories; empty = all
    std::vector<std::string> powerClasses;  // allowed classes/prefixes; empty = all
    std::vector<std::string> combatStyles;  // allowed weapon styles; empty = all
    std::vector<std::string> excludedIds;
    // Guaranteed featured/pinned item ids (explicit overrides).
    std::vector<std::string> featuredIds;
    int techniqueCount{3};
    // Optional signature guarantee: pin guaranteedSlots picks at or above
    // guaranteedBand before filling the rest from normal weights.
    std::string guaranteedBand;
    int guaranteedSlots{0};
    bool allowWeapon{true};
    bool allowArmor{true};
    bool includeManuals{false};
};

struct ShopProfileDefinition {
    std::string id;
    std::vector<std::string> includeCategories; // empty = all (except excluded)
    std::vector<std::string> excludeCategories;
    std::unordered_map<std::string, double> bandWeights;
    std::string minBand;
    std::string maxBand;
    int minItems{0};
    int maxItems{6};
    double maxNormalizedValue{0.0};
    bool requireShopEligible{true};
    bool includeGenerated{true};
    // Optional base budget whose tier/band/value rules extend this profile.
    std::string itemBudgetId;
    int tierMin{0};
    int tierMax{12};
    bool capByTownTier{true};
};

struct ContainerProfileDefinition {
    std::string id;
    int tierOffset{0};
    int minTier{0};
    int maxTier{12};
    std::string itemBudgetId;
    int maxRolls{4};
    // site: adjust the parent site's tier; town: adjust the town's tier;
    // fixed: use minTier..maxTier as authored.
    std::string sourceTierMode{"site"};
};

// Biome/location resource pool selected through the shared item catalog.
// Environment tags are matched against biome/location tags (all required tags
// and anyTags must match; excludedTags must not). Explicit authored resources
// always remain as local specialties and are never replaced by the pool.
struct GatheringPoolDefinition {
    std::string id;
    std::vector<std::string> tags;
    std::vector<std::string> anyTags;
    std::vector<std::string> excludedTags;
    std::vector<std::string> categories;
    std::vector<std::string> powerClasses;
    int tierMin{0};
    int tierMax{12};
    std::unordered_map<std::string, double> bandWeights;
    std::string minBand;
    std::string maxBand;
    double maxNormalizedValue{0.0};
    bool requireShopEligible{true};
    bool excludeUnique{true};
    bool allowGenerated{true};
    double minAbundance{0.5};
    double maxAbundance{1.2};
    std::string attribute{"insight"};
    std::string toolCategory;
    double danger{0.0};
    int minItems{1};
    int maxItems{3};
    std::vector<std::string> featuredIds;
    std::vector<std::string> excludedIds;
    // Environmental influence (v53): weather/season ids map to multiplier
    // weights; tool tier and depletion settings gate harvesting.
    std::unordered_map<std::string, double> weatherWeights;
    std::unordered_map<std::string, double> seasonWeights;
    int toolTierMin{0};
    double depletionSensitivity{0.0};
    int regrowDays{0};
    double rareFindChance{0.0};
    bool hidden{false};
    int minDivineSense{0};
};

// Named kit/budget profile used by background starting kits, organization
// rank stores, and quest reward pools. Fixed item ids stay explicit; the
// optional budget contributes deterministic catalog picks.
struct KitDefinition {
    std::string id;
    std::string name;
    std::vector<std::string> fixedItemIds;
    std::string itemBudgetId;
    int poolCount{0};
    bool requireShopEligible{true};
};

} // namespace terra::registry
