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
                                                    double baseSoulDamage,
                                                    double damageScale = 1.0);
    static terra::core::CombatResult attemptFlee(terra::core::Combatant& runner,
                                                 terra::core::Combatant& pursuer,
                                                 bool followingFailedAttack);
    static terra::core::CombatResult useOffensiveSkill(terra::core::Combatant& attacker,
                                                       terra::core::Combatant& defender,
                                                       const terra::core::CombatSkill& skill,
                                                       terra::core::CombatAction reaction,
                                                       double damageScale = 1.0);
    static terra::core::CombatResult resolveAttackAgainstDefense(terra::core::Combatant& attacker,
                                                                  terra::core::Combatant& defender,
                                                                  const terra::core::CombatSkill& attack,
                                                                  const terra::core::CombatSkill& defense,
                                                                  double damageScale = 1.0);
    static terra::core::CombatResult useDefensiveSkill(terra::core::Combatant& defender,
                                                       terra::core::Combatant& attacker,
                                                       const terra::core::CombatSkill& skill,
                                                       double incomingPhysicalDamage,
                                                       double incomingSoulDamage);
    static terra::core::CombatResult useQuickDefense(terra::core::Combatant& defender,
                                                       terra::core::Combatant& attacker,
                                                       const terra::core::CombatSkill& skill,
                                                       double incomingPhysicalDamage,
                                                       double incomingSoulDamage);
    static double restoreQiAfterRound(terra::core::Combatant& fighter, double maximumQi);
    static terra::core::CombatResult performBasicAttack(terra::core::Combatant& attacker,
                                                        terra::core::Combatant& defender,
                                                        double damageScale = 1.0);
    static terra::core::CombatResult performBasicDefense(terra::core::Combatant& defender,
                                                         double incomingPhysicalDamage,
                                                         double incomingSoulDamage);
    static terra::core::CombatResult resolveReaction(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, terra::core::CombatAction reaction,
        double physical, double soul);
    static terra::core::CombatResult reactToAttack(terra::core::Combatant& defender,
                                                   terra::core::Combatant& attacker,
                                                   terra::core::CombatAction reaction,
                                                   double incomingPhysicalDamage,
                                                   double incomingSoulDamage);
    static double slowerAttackDamageScale(const terra::core::Combatant& faster,
                                          const terra::core::Combatant& slower);
};

} // namespace terra::systems
