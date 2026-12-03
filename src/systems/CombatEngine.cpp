#include "CombatEngine.h"

#include <algorithm>
#include <random>

namespace terra::systems {
namespace {
std::mt19937& rng() { static std::mt19937 engine{std::random_device{}()}; return engine; }
bool check(double chance) { return std::bernoulli_distribution(std::clamp(chance, 0.0, 1.0))(rng()); }
}

terra::core::CombatResult CombatEngine::resolveAttack(terra::core::Combatant& attacker,
                                                       terra::core::Combatant& defender,
                                                       terra::core::CombatAction reaction,
                                                       double basePhysicalDamage,
                                                       double baseSoulDamage) {
    terra::core::CombatResult result;
    if (!attacker.alive || !defender.alive) { result.message = "Combatant is already defeated."; return result; }
    double mitigation = 0.0;
    if (reaction == terra::core::CombatAction::Evade && check(0.55)) {
        result.message = defender.name + " evades the attack.";
        return result;
    }
    if (reaction == terra::core::CombatAction::Parry && check(0.65)) mitigation = 0.65;
    if (reaction == terra::core::CombatAction::QuickDefense && check(0.8)) mitigation = 0.35;
    const double physical = std::max(0.0, basePhysicalDamage + attacker.strength - defender.bodyDefense) * (1.0 - mitigation);
    const double soul = std::max(0.0, baseSoulDamage - defender.soulDefense) * (1.0 - mitigation);
    defender.physicalHp = std::max(0.0, defender.physicalHp - physical);
    defender.soulHp = std::max(0.0, defender.soulHp - soul);
    defender.alive = defender.physicalHp > 0.0 && defender.soulHp > 0.0;
    result.physicalDamage = physical;
    result.soulDamage = soul;
    result.combatEnded = !defender.alive;
    result.message = defender.alive ? "Attack resolved." : defender.name + " is defeated.";
    return result;
}

terra::core::CombatResult CombatEngine::attemptFlee(terra::core::Combatant& runner,
                                                     terra::core::Combatant& pursuer,
                                                     bool followingFailedAttack) {
    terra::core::CombatResult result;
    const double effectiveSpeed = runner.speed * (followingFailedAttack ? 0.75 : 1.0);
    if (check(effectiveSpeed / std::max(0.1, effectiveSpeed + pursuer.speed))) {
        result.playerEscaped = true;
        result.combatEnded = true;
        result.message = runner.name + " escapes combat.";
        return result;
    }
    const double critical = std::max(1.0, pursuer.strength * 2.0);
    runner.physicalHp = std::max(0.0, runner.physicalHp - std::max(0.0, critical - runner.bodyDefense));
    runner.alive = runner.physicalHp > 0.0 && runner.soulHp > 0.0;
    result.physicalDamage = std::max(0.0, critical - runner.bodyDefense);
    result.combatEnded = true;
    result.message = runner.alive ? "Caught fleeing: guaranteed critical hit; combat resumes." : runner.name + " is defeated while fleeing.";
    return result;
}

terra::core::CombatResult CombatEngine::useOffensiveSkill(terra::core::Combatant& attacker,
                                                           terra::core::Combatant& defender,
                                                           const terra::core::CombatSkill& skill,
                                                           terra::core::CombatAction reaction) {
    if (skill.defensive || attacker.currentQi < skill.qiCost || attacker.physicalStamina < skill.staminaCost) {
        return {"Skill unavailable: wrong type or insufficient resources.", 0.0, 0.0, false, false};
    }
    attacker.currentQi -= skill.qiCost;
    attacker.physicalStamina -= skill.staminaCost;
    return resolveAttack(attacker, defender, reaction, skill.physicalDamage, skill.soulDamage);
}

terra::core::CombatResult CombatEngine::useDefensiveSkill(terra::core::Combatant& defender,
                                                           terra::core::Combatant& attacker,
                                                           const terra::core::CombatSkill& skill,
                                                           double incomingPhysicalDamage,
                                                           double incomingSoulDamage) {
    if (!skill.defensive || defender.currentQi < skill.qiCost || defender.physicalStamina < skill.staminaCost)
        return {"Defense unavailable: wrong type or insufficient resources.", 0.0, 0.0, false, false};
    defender.currentQi -= skill.qiCost;
    defender.physicalStamina -= skill.staminaCost;
    const double physical = std::max(0.0, incomingPhysicalDamage - defender.bodyDefense - skill.physicalDefense);
    const double soul = std::max(0.0, incomingSoulDamage - defender.soulDefense - skill.soulDefense);
    defender.physicalHp = std::max(0.0, defender.physicalHp - physical);
    defender.soulHp = std::max(0.0, defender.soulHp - soul);
    defender.alive = defender.physicalHp > 0.0 && defender.soulHp > 0.0;
    return {defender.alive ? skill.name + " absorbs part of the attack." : defender.name + " is defeated.",
            physical, soul, !defender.alive, false};
}

} // namespace terra::systems
