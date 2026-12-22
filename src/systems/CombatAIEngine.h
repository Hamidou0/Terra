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
    // Picks the highest applicable learned reaction technique for a Parry or
    // Evade reaction. Guard techniques are never returned for these subtypes.
    static const terra::core::CombatSkill* bestReactionSkill(
        const std::vector<terra::core::CombatSkill>& skills,
        const std::string& defenseKind,
        const terra::core::Combatant* defender = nullptr);
};

} // namespace terra::systems
