#pragma once

#include "core/Combat.h"

#include <vector>

namespace terra::systems {

class CombatAIEngine {
public:
    // Novice picks randomly; Trained favors efficient output; Tactical reacts to
    // low resources; Genius uses stronger cost/speed/defense weighting.
    static terra::core::CombatAIChoice chooseAction(const std::vector<terra::core::CombatSkill>& skills,
                                                     terra::core::CombatAITier tier,
                                                     double currentQi,
                                                     double currentStamina,
                                                     const terra::core::CombatSkill* opponentLastSkill = nullptr);
};

} // namespace terra::systems
