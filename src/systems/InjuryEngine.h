#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

// Converts combat anatomy damage into persistent injuries and advances their
// natural/healing clock. Injury state reduces anatomy integrity, which already
// feeds DerivedStatsEngine efficiency.
class InjuryEngine {
public:
    InjuryEngine(const registry::GameDataRegistry& data, const config::BalanceConfig& balance);

    void syncFromCombat(core::Character& character, const core::Combatant& combatant) const;
    // Returns the number of injuries that finished healing.
    int advanceHours(core::Character& character, double hours) const;
    bool treat(core::Character& character, const std::string& injuryId) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
