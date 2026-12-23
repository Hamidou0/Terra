#pragma once

#include "config/BalanceConfig.h"
#include "core/Economy.h"
#include "core/Inventory.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemCatalogData.h"
#include "registry/ItemRegistry.h"
#include "systems/ItemPowerClassifier.h"

#include <cstdint>
#include <string>
#include <vector>

namespace terra::systems {

// One catalog query. Explicit pinned/featured ids are supplied separately via
// guaranteedIds so authored overrides keep working while automatic pools obey
// tier, band, currency, value and eligibility gates.
struct ItemPoolFilter {
    int tierMin{0};
    int tierMax{12};
    std::vector<std::string> categories;
    std::vector<std::string> powerClasses;
    std::vector<std::string> combatStyles;
    // Derived/authored item tags (IngredientPool::tagsForItem). Useful for
    // natural resource pools that must exclude e.g. prepared dishes.
    std::vector<std::string> requiredTags;
    std::vector<std::string> excludedTags;
    std::vector<core::Currency> currencies;
    bool requireShopEligible{true};
    bool excludeUnique{true};
    bool allowGenerated{true};
    std::string minBand;
    std::string maxBand;
    std::unordered_map<std::string, double> bandWeights;
    // Value cap in normalized gold (0 = uncapped).
    double maxNormalizedValue{0.0};
    double goldPerSpiritStone{10000.0};
    // Town-tier caps: bad/common bands cap at commonBandTierCap, rare and
    // legendary bands cap at rareBandTierCap; materials use materialTierCap.
    int commonBandTierCap{12};
    int rareBandTierCap{12};
    int materialTierCap{12};
    std::vector<std::string> excludedIds;
    std::vector<std::string> guaranteedIds;
};

class ItemCatalog {
public:
    ItemCatalog(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                const config::BalanceConfig* balance = nullptr);

    const registry::GameDataRegistry& data() const { return data_; }
    const registry::ItemRegistry& items() const { return items_; }
    const ItemPowerClassifier& classifier() const { return classifier_; }

    const PowerInfo* itemInfo(const std::string& itemId) const;
    const PowerInfo* techniqueInfo(const std::string& techniqueId) const;
    PowerInfo evaluateItem(const core::ItemDefinition& item) const;

    double normalizedValue(const core::ItemDefinition& item, double goldPerSpiritStone) const;
    double defaultGoldPerSpiritStone() const;
    bool matches(const core::ItemDefinition& item, const ItemPoolFilter& filter,
                 const PowerInfo& info, double goldPerSpiritStone) const;
    std::vector<const core::ItemDefinition*> candidates(const ItemPoolFilter& filter) const;
    // Deterministic weighted selection without replacement. Guaranteed ids are
    // prepended first; `count` is the total number of returned ids.
    std::vector<std::string> select(const ItemPoolFilter& filter, int count,
                                    std::uint64_t seed) const;
    std::string auditReport() const { return classifier_.auditReport(); }
    std::string coverageReport() const;

    static std::uint64_t stableHash(const std::string& text);
    static ItemPoolFilter filterFromBudget(const registry::ItemBudgetDefinition& budget,
                                           double goldPerSpiritStone,
                                           int tierShift = 0,
                                           int tierFloor = 0);

private:
    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig* balance_;
    ItemPowerClassifier classifier_;
};

} // namespace terra::systems
