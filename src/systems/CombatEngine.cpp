#include "CombatEngine.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace terra::systems {
namespace {
std::mt19937& rng() { static std::mt19937 engine{std::random_device{}()}; return engine; }
bool check(double chance) { return std::bernoulli_distribution(std::clamp(chance, 0.0, 1.0))(rng()); }

void applyDamage(terra::core::Combatant& target, double physical, double soul, const std::string& anatomyNode = "torso") {
    target.soulHp = std::clamp(target.soulHp - std::max(0.0, soul), 0.0, target.maximumSoulHp);
    if (target.anatomyHealth.empty()) target.anatomyHealth = {{"head", 100}, {"torso", 100}, {"arm", 100}, {"leg", 100}};
    const double applied = std::max(0.0, physical);
    const auto node = anatomyNode.empty() ? "torso" : anatomyNode;
    target.anatomyHealth[node] = std::max(0.0, target.anatomyHealth[node] - applied);
    const double head = target.anatomyHealth.contains("head") ? target.anatomyHealth.at("head") : 100.0;
    const double torso = target.anatomyHealth.contains("torso") ? target.anatomyHealth.at("torso") : 100.0;
    const double arm = target.anatomyHealth.contains("arm") ? target.anatomyHealth.at("arm") : 100.0;
    const double leg = target.anatomyHealth.contains("leg") ? target.anatomyHealth.at("leg") : 100.0;
    target.physicalHp = target.maximumPhysicalHp * std::clamp((head * 2.0 + torso + (arm + leg) * 0.5) / 400.0, 0.0, 1.0);
    target.alive = target.physicalHp > 0.0 && target.soulHp > 0.0;
}

double incomingPhysical(const terra::core::Combatant& attacker, double base) {
    return std::max(0.0, base + attacker.strength);
}
}

terra::core::CombatResult CombatEngine::resolveAttack(terra::core::Combatant& attacker,
        terra::core::Combatant& defender, terra::core::CombatAction,
        double basePhysicalDamage, double baseSoulDamage, double damageScale) {
    if (!attacker.alive || !defender.alive) return {"Combatant is already defeated.", 0, 0, true, false};
    if (attacker.staggeredTurns > 0) {
        --attacker.staggeredTurns;
        return {attacker.name + " is staggered and cannot attack.", 0, 0, false, false};
    }
    const double momentumBonus = std::clamp(attacker.momentum, 0.0, 10.0) * 0.05;
    const double physical = std::max(0.0, basePhysicalDamage + attacker.strength - defender.bodyDefense) * std::clamp(damageScale, 0.0, 1.0) * (1.0 + momentumBonus);
    const double soul = std::max(0.0, baseSoulDamage - defender.soulDefense) * std::clamp(damageScale, 0.0, 1.0) * (1.0 + momentumBonus);
    applyDamage(defender, physical, soul, attacker.targetAnatomy);
    attacker.momentum = std::max(0.0, attacker.momentum - 1.0);
    if (physical > 0.0 || soul > 0.0) attacker.momentum += 0.5;
    return {defender.alive ? "Attack resolved." : defender.name + " is defeated.", physical, soul, !defender.alive, false};
}

terra::core::CombatResult CombatEngine::attemptFlee(terra::core::Combatant& runner,
        terra::core::Combatant& pursuer, bool followingFailedAttack) {
    const double effectiveSpeed = runner.speed * (followingFailedAttack ? 0.75 : 1.0) + runner.momentum;
    if (check(effectiveSpeed / std::max(0.1, effectiveSpeed + pursuer.speed + pursuer.momentum)))
        return {runner.name + " escapes combat.", 0, 0, true, true};
    const double hit = std::max(0.0, pursuer.strength * 2.0 - runner.bodyDefense);
    applyDamage(runner, hit, 0.0);
    return {runner.alive ? "Caught fleeing: guaranteed critical hit; this exchange ends." : runner.name + " is defeated while fleeing.", hit, 0, true, false};
}

terra::core::CombatResult CombatEngine::useOffensiveSkill(terra::core::Combatant& attacker,
        terra::core::Combatant& defender, const terra::core::CombatSkill& skill, terra::core::CombatAction reaction, double damageScale) {
    if (skill.defensive || !attacker.sharedCurrentQi || *attacker.sharedCurrentQi < skill.qiCost || attacker.physicalStamina < skill.staminaCost)
        return {"Skill unavailable: wrong type or insufficient resources.", 0, 0, false, false};
    *attacker.sharedCurrentQi -= skill.qiCost;
    attacker.physicalStamina -= skill.staminaCost;
    return resolveAttack(attacker, defender, reaction, skill.physicalDamage, skill.soulDamage, damageScale);
}

terra::core::CombatResult CombatEngine::resolveAttackAgainstDefense(terra::core::Combatant& attacker,
        terra::core::Combatant& defender, const terra::core::CombatSkill& attack,
        const terra::core::CombatSkill& defense, double damageScale) {
    if (attack.defensive || !defense.defensive || !attacker.sharedCurrentQi || !defender.sharedCurrentQi ||
        *attacker.sharedCurrentQi < attack.qiCost || *defender.sharedCurrentQi < defense.qiCost ||
        attacker.physicalStamina < attack.staminaCost || defender.physicalStamina < defense.staminaCost)
        return {"Attack-versus-defense unavailable: a skill type or resource requirement is not met.", 0, 0, false, false};

    *attacker.sharedCurrentQi -= attack.qiCost;
    attacker.physicalStamina -= attack.staminaCost;
    *defender.sharedCurrentQi -= defense.qiCost;
    defender.physicalStamina -= defense.staminaCost;
    const double scale = std::clamp(damageScale, 0.0, 1.0) * (1.0 + std::clamp(attacker.momentum, 0.0, 10.0) * 0.05);
    const double physical = std::max(0.0, attack.physicalDamage + attacker.strength - defender.bodyDefense - defense.physicalDefense) * scale;
    const double soul = std::max(0.0, attack.soulDamage - defender.soulDefense - defense.soulDefense) * scale;
    applyDamage(defender, physical, soul, attacker.targetAnatomy);
    attacker.momentum = std::max(0.0, attacker.momentum - 0.5);
    return {defender.alive ? defense.name + " absorbs the attack." : defender.name + " is defeated.", physical, soul, !defender.alive, false};
}

terra::core::CombatResult CombatEngine::useDefensiveSkill(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, const terra::core::CombatSkill& skill,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    if (!skill.defensive || !defender.sharedCurrentQi || *defender.sharedCurrentQi < skill.qiCost || defender.physicalStamina < skill.staminaCost)
        return {"Defense unavailable: wrong type or insufficient resources.", 0, 0, false, false};
    *defender.sharedCurrentQi -= skill.qiCost;
    defender.physicalStamina -= skill.staminaCost;
    const double physical = std::max(0.0, incomingPhysical(attacker, incomingPhysicalDamage) - defender.bodyDefense - skill.physicalDefense);
    const double soul = std::max(0.0, incomingSoulDamage - defender.soulDefense - skill.soulDefense);
    applyDamage(defender, physical, soul);
    return {defender.alive ? skill.name + " mitigates the incoming attack." : defender.name + " is defeated.", physical, soul, !defender.alive, false};
}

terra::core::CombatResult CombatEngine::useQuickDefense(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, const terra::core::CombatSkill& skill,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    if (!skill.defensive) return {"Quick Defense requires a learned defensive skill.", 0, 0, false, false};
    if (!defender.sharedCurrentQi || *defender.sharedCurrentQi < skill.qiCost || defender.physicalStamina < skill.staminaCost)
        return {"Quick Defense failed: insufficient Qi or stamina.", 0, 0, false, false};
    *defender.sharedCurrentQi -= skill.qiCost;
    defender.physicalStamina -= skill.staminaCost;
    const double dexRatio = defender.dexterity / std::max(0.01, attacker.dexterity);
    if (dexRatio < skill.quickDefenseAttributeRequirement)
    {
        auto failed = performBasicDefense(defender, incomingPhysical(attacker, incomingPhysicalDamage), incomingSoulDamage);
        failed.message = "Quick Defense failed its Dexterity check; " + failed.message;
        return failed;
    }
    const double physical = std::max(0.0, incomingPhysical(attacker, incomingPhysicalDamage) - defender.bodyDefense - skill.physicalDefense * 0.5);
    const double soul = std::max(0.0, incomingSoulDamage - defender.soulDefense - skill.soulDefense * 0.5);
    applyDamage(defender, physical, soul);
    return {defender.alive ? "Quick Defense succeeded using " + skill.name + " at half strength." : defender.name + " is defeated.", physical, soul, !defender.alive, false};
}

double CombatEngine::restoreQiAfterRound(terra::core::Combatant& fighter, double maximumQi) {
    if (!fighter.sharedCurrentQi || maximumQi <= 0.0) return 0.0;
    const double before = *fighter.sharedCurrentQi;
    *fighter.sharedCurrentQi = std::clamp(before + std::max(0.0, fighter.qiRecoveryPerRound), 0.0, maximumQi);
    return *fighter.sharedCurrentQi - before;
}

terra::core::CombatResult CombatEngine::performBasicAttack(terra::core::Combatant& attacker, terra::core::Combatant& defender, double damageScale) {
    return resolveAttack(attacker, defender, terra::core::CombatAction::Attack, 2.0, 0.0, damageScale);
}

terra::core::CombatResult CombatEngine::performBasicDefense(terra::core::Combatant& defender,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    const double physical = std::max(0.0, incomingPhysicalDamage - defender.bodyDefense);
    const double soul = std::max(0.0, incomingSoulDamage - defender.soulDefense);
    applyDamage(defender, physical, soul);
    return {defender.alive ? "Basic defense takes the full attack against natural defenses." : defender.name + " is defeated.", physical, soul, !defender.alive, false};
}

terra::core::CombatResult CombatEngine::resolveReaction(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, terra::core::CombatAction reaction, double physical, double soul) {
    const double rawPhysical = incomingPhysical(attacker, physical);
    if (reaction == terra::core::CombatAction::Endure || reaction == terra::core::CombatAction::Defend)
        return performBasicDefense(defender, rawPhysical, soul);
    const double dexRatio = defender.dexterity / std::max(0.01, attacker.dexterity);
    if (reaction == terra::core::CombatAction::Evade) {
        const double successChance = std::clamp((dexRatio - 0.5) / 0.5 * 0.8, 0.0, 0.8);
        if (check(successChance)) {
            const double takenPhysical = std::max(0.0, rawPhysical - defender.bodyDefense) * 0.3;
            const double takenSoul = std::max(0.0, soul - defender.soulDefense) * 0.3;
            applyDamage(defender, takenPhysical, takenSoul);
            return {"Evade succeeded; 70% of the post-defense damage was avoided.", takenPhysical, takenSoul, !defender.alive, false};
        }
        auto failed = performBasicDefense(defender, rawPhysical, soul);
        failed.message = "Evade failed: the incoming attack was not avoided. " + failed.message;
        return failed;
    }
    if (reaction == terra::core::CombatAction::Parry) {
        if (dexRatio < 0.8 || defender.strength < attacker.strength * 0.7 || !check(std::clamp((dexRatio - 0.5) / 0.5 * 0.8, 0.0, 0.8)))
        {
            auto failed = performBasicDefense(defender, rawPhysical, soul);
            failed.message = "Parry failed: the Dexterity/Strength requirement or success roll was not met. " + failed.message;
            return failed;
        }
        const double takenPhysical = std::max(0.0, rawPhysical - defender.bodyDefense) * 0.1;
        const double takenSoul = std::max(0.0, soul - defender.soulDefense) * 0.1;
        applyDamage(defender, takenPhysical, takenSoul);
        defender.momentum += 3.0;
        return {defender.alive ? "Parry succeeded; momentum surged for the next exchange." : defender.name + " is defeated.", takenPhysical, takenSoul, !defender.alive, false};
    }
    if (reaction == terra::core::CombatAction::QuickDefense)
        return {"Choose a learned defensive technique for Quick Defense.", 0, 0, false, false};
    return performBasicDefense(defender, rawPhysical, soul);
}

terra::core::CombatResult CombatEngine::reactToAttack(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, terra::core::CombatAction reaction,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    return resolveReaction(defender, attacker, reaction, incomingPhysicalDamage, incomingSoulDamage);
}

double CombatEngine::slowerAttackDamageScale(const terra::core::Combatant& faster,
        const terra::core::Combatant& slower) {
    if (faster.speed + faster.momentum >= 3.0 * std::max(0.01, slower.speed + slower.momentum)) return 0.0;
    const double strengthRatio = slower.strength / std::max(0.01, faster.strength);
    if (strengthRatio < 0.70) return 0.0;
    return std::clamp(0.35 + (strengthRatio - 0.70) * (0.60 / 1.30), 0.35, 0.95);
}

} // namespace terra::systems
