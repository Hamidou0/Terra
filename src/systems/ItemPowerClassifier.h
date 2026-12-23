#pragma once

#include "core/Inventory.h"
#include "registry/Definitions.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

#include <string>
#include <unordered_map>

namespace terra::systems {

// Realm-relative power classification resolved for one item or technique.
// These values are a runtime cache; they are never serialized into saves.
struct PowerInfo {
    std::string powerClass;
    std::string powerFamily;
    int realmTier{0};
    double metric{0.0};
    double baseline{1.0};
    double ratio{1.0};
    double logRatio{0.0};
    std::string computedBand{"common"};
    std::string powerBand{"common"};
    bool overridden{false};
    bool valueBased{false};
    bool valid{false};

    bool isAtLeast(const std::string& band) const;
};

int powerBandRank(const std::string& band); // bad=0, common=1, rare=2, legendary=3, unknown=-1
const char* powerBandName(int rank);

// Classifies items and techniques relative to fixed per-class, per-tier
// baselines from data/item_power_scale.json + data/material_tiers.json.
class ItemPowerClassifier {
public:
    ItemPowerClassifier(const registry::GameDataRegistry& data,
                        const registry::ItemRegistry& items);

    const PowerInfo& itemInfo(const core::ItemDefinition& item) const;
    const PowerInfo* itemInfo(const std::string& itemId) const;
    const PowerInfo* techniqueInfo(const std::string& techniqueId) const;
    // Uncached evaluation for crafted/generated instances with final stats.
    PowerInfo evaluateItem(const core::ItemDefinition& item) const;
    PowerInfo evaluateTechnique(const registry::TechniqueDefinition& technique) const;

    std::string auditReport() const;

private:
    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    mutable std::unordered_map<std::string, PowerInfo> itemCache_;
    mutable std::unordered_map<std::string, PowerInfo> techniqueCache_;

    void ensureBuilt() const;
    double baselineFor(const std::string& family, const std::string& powerClass,
                       int tier, bool valueBased, bool& resolved) const;
    double valueBaselineFor(const std::string& family, const std::string& powerClass) const;
    PowerInfo finalize(PowerInfo info, const std::string& bandOverride) const;
    std::string deriveItemClass(const core::ItemDefinition& item,
                                std::string& family) const;

    mutable bool built_{false};
};

} // namespace terra::systems
