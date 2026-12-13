#include "BodySpeed.h"

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "registry/GameDataRegistry.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

double bodySpeedFactor(const core::Character& character,
                       const config::BalanceConfig& balance) {
    const double baseline = std::max(0.01, balance.activity.jobAttributeBaseline);
    const double score =
        (core::effectiveAttributeValue(character, "dexterity") *
                balance.character.speedDexterityWeight +
            core::effectiveAttributeValue(character, "strength") *
                balance.character.speedStrengthWeight +
            core::effectiveAttributeValue(character, "constitution") *
                balance.character.speedConstitutionWeight) /
        baseline;
    // Diminishing returns: 4x the baseline body is 2x faster, 100x is capped.
    const double factor = 1.0 / std::sqrt(std::max(1.0, score));
    return std::clamp(factor, balance.character.speedMinimumFactor,
        balance.character.speedMaximumFactor);
}

double realmSpeedMultiplier(const core::Character& character,
                            const registry::GameDataRegistry& data) {
    const auto& realms = data.realms();
    std::size_t index = realms.size();
    for (std::size_t i = 0; i < realms.size(); ++i) {
        if (realms[i].id == character.cultivation.realmId) {
            index = i;
            break;
        }
    }
    if (index == realms.size()) return 1.0;
    double multiplier = 1.0;
    for (std::size_t i = 0; i <= index; ++i)
        multiplier *= std::max(0.0, realms[i].coreAttributeMultiplier);
    return multiplier > 0.0 ? multiplier : 1.0;
}

double physicalLaborSpeed(const core::Character& character,
                          const config::BalanceConfig& balance,
                          const registry::GameDataRegistry& data) {
    const double body = std::max(0.01, bodySpeedFactor(character, balance));
    return realmSpeedMultiplier(character, data) / body;
}

} // namespace terra::systems
