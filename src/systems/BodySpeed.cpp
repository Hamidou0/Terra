#include "BodySpeed.h"

#include "config/BalanceConfig.h"
#include "core/Character.h"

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

} // namespace terra::systems
