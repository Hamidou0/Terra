#pragma once

#include "core/Combat.h"

namespace terra::systems {

class CombatEngine {
public:
    static terra::core::CombatResult resolveAttack(terra::core::Combatant& attacker,
                                                    terra::core::Combatant& defender,
                                                    terra::core::CombatAction reaction,
                                                    double basePhysicalDamage,
                                                    double baseSoulDamage);
    static terra::core::CombatResult attemptFlee(terra::core::Combatant& runner,
                                                 terra::core::Combatant& pursuer,
                                                 bool followingFailedAttack);
};

} // namespace terra::systems
