#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Inventory.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/BloodEngine.h"

#include <string>

namespace terra::systems {

struct ConsumableOutcome {
    bool success{false};
    bool overcap{false};
    double toxinMultiplierApplied{1.0};
    double permanentApplied{0.0};
    std::string message;
};

// Shared pill/consumable resolution (plan §7/§8). The caller owns inventory
// removal; this applies effects, typed toxins (torso for ingestion), cures,
// and the per-character permanent-contribution ledger caps. Natural training
// never routes here, so training stays uncapped.
class ConsumableEngine {
public:
    ConsumableEngine(const registry::GameDataRegistry& data,
                     const config::BalanceConfig& balance)
        : data_(data), balance_(balance), blood_(data, balance) {}

    ConsumableOutcome use(core::Character& character, const core::ItemDefinition& item) const;

    // Ledger-capped permanent gain helpers (also used by GameSession Eat /
    // UseBreakthroughItem wrappers). Each returns the actually-applied gain.
    double cappedGain(core::Character& character, const std::string& key,
                      double nominal, double cap) const;
    double applyAttributeGain(core::Character& character, const std::string& attributeId,
                              double nominal, int tier) const;
    double applyMeridianGain(core::Character& character, double nominal, int tier) const;
    double applyMaximumQiGain(core::Character& character, double nominal, int tier) const;
    double applyBodyTempering(core::Character& character, double nominal, int tier) const;
    double applyBloodTempering(core::Character& character, double nominal, int tier) const;
    double ledgerCap(const std::string& key, int tier) const;
    bool isPermanentKey(const std::string& key) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
    BloodEngine blood_;
};

} // namespace terra::systems
