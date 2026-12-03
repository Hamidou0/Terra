#pragma once

#include "core/Combat.h"

#include <vector>

namespace terra::systems {

class CombatAIEngine {
public:
    // Novice is the only implemented tier: choose uniformly from affordable skills.
    // Higher tiers are reserved for later behavior (prediction, counters, and tactics).
    static terra::core::CombatAIChoice chooseAction(const std::vector<terra::core::CombatSkill>& skills,
                                                     terra::core::CombatAITier tier,
                                                     double currentQi,
                                                     double currentStamina);
};

} // namespace terra::systems
