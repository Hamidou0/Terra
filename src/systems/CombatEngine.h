#pragma once

#include "core/Combat.h"
#include "core/Inventory.h"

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
    static terra::core::CombatResult useOffensiveSkill(terra::core::Combatant& attacker,
                                                       terra::core::Combatant& defender,
                                                       const terra::core::CombatSkill& skill,
                                                       terra::core::CombatAction reaction);
    static terra::core::CombatResult useDefensiveSkill(terra::core::Combatant& defender,
                                                       terra::core::Combatant& attacker,
                                                       const terra::core::CombatSkill& skill,
                                                       double incomingPhysicalDamage,
                                                       double incomingSoulDamage);
};

} // namespace terra::systems
