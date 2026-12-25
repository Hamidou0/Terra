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

    void syncFromCombat(core::Character& character, core::Combatant& combatant) const;
    // Applies environmental burn to one non-blood anatomy node without the
    // combat scratch reset. Creates/refreshes at most one persistent Injury
    // per node (type "environmental_burn"); no burn Ailment is created.
    // Returns true when a Critical burn injury is newly created or upgraded.
    bool applyEnvironmentalBurn(core::Character& character,
                                const std::string& hazardId,
                                const std::string& nodeId, double amount) const;
    // Returns the number of injuries that finished healing.
    int advanceHours(core::Character& character, double hours) const;
    bool treat(core::Character& character, const std::string& injuryId) const;
    // Inflicts an ailment (soul/sickness/toxin/curse) unless the same
    // kind+source is already active. Returns true when newly inflicted.
    bool inflictAilment(core::Character& character, const std::string& kind,
                        core::InjurySeverity severity, const std::string& source,
                        const std::string& description) const;
    // Cures the first ailment carrying the given cure tag (item/clinic use).
    bool cureAilment(core::Character& character, const std::string& cureTag) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
