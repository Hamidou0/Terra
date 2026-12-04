#include "CombatEngine.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace terra::systems {
namespace {
std::mt19937& rng() { static std::mt19937 engine{std::random_device{}()}; return engine; }
bool check(double chance) { return std::bernoulli_distribution(std::clamp(chance, 0.0, 1.0))(rng()); }
}

void CombatEngine::applyDamage(terra::core::Combatant& target, double physical, double soul,
                               const std::string& anatomyNode) {
    const double prePhysical = std::max(0.0, physical);
    const double preSoul = std::max(0.0, soul);
    double appliedPhysical = prePhysical;
    double appliedSoul = preSoul;
    if (target.armorDurability > 0) {
        const auto mitigate = [&target](double damage, double percent, double cap, bool physicalHit) {
            if (damage <= 0.0 || percent <= 0.0 || cap <= 0.0) return damage;
            const double reduction = std::min(damage * std::clamp(percent, 0.0, 1.0), cap);
            if (reduction <= 0.0) return damage;
            if (damage >= cap * 2.0) {
                target.armorDurability = 0;
                target.pendingArmorDurabilityLoss = std::max(target.pendingArmorDurabilityLoss,
                    target.armorMaximumDurability);
            } else if (damage > cap) {
                ++target.pendingArmorDurabilityLoss;
            }
            (void)physicalHit;
            return std::max(0.0, damage - reduction);
        };
        appliedPhysical = mitigate(prePhysical, target.armorPhysicalReductionPercent,
            target.armorPhysicalAbsorptionCap, true);
        appliedSoul = mitigate(preSoul, target.armorSoulReductionPercent,
            target.armorSoulAbsorptionCap, false);
    }
    target.soulHp = std::clamp(target.soulHp - appliedSoul, 0.0, target.maximumSoulHp);
    if (target.anatomyHealth.empty()) {
        target.anatomyHealth = {{"head", 100.0}, {"torso", 100.0}, {"arm", 100.0}, {"leg", 100.0}};
        target.anatomyMaximumHealth = target.anatomyHealth;
        target.anatomyWeights = {{"head", 2.0}, {"torso", 1.0}, {"arm", 0.5}, {"leg", 0.5}};
        target.anatomySoulNodes = {{"head", false}, {"torso", false}, {"arm", false}, {"leg", false}};
    }

    std::string node = anatomyNode;
    if (!target.anatomyHealth.contains(node)) {
        node.clear();
        for (const auto& [id, health] : target.anatomyHealth) {
            (void)health;
            if (!target.anatomySoulNodes[id]) { node = id; break; }
        }
        if (node.empty()) node = target.anatomyHealth.begin()->first;
    }
    const auto applied = std::max(0.0, appliedPhysical);
    const double maximum = target.anatomyMaximumHealth.contains(node)
        ? std::max(0.001, target.anatomyMaximumHealth.at(node)) : 100.0;
    target.anatomyHealth[node] = std::max(0.0, target.anatomyHealth[node] - applied);

    double weighted = 0.0;
    double total = 0.0;
    for (const auto& [id, health] : target.anatomyHealth) {
        if (target.anatomySoulNodes.contains(id) && target.anatomySoulNodes.at(id)) continue;
        const double weight = target.anatomyWeights.contains(id) ? target.anatomyWeights.at(id) : 1.0;
        const double maxHealth = target.anatomyMaximumHealth.contains(id)
            ? std::max(0.001, target.anatomyMaximumHealth.at(id)) : 100.0;
        weighted += weight * std::clamp(health / maxHealth, 0.0, 1.0);
        total += weight;
    }
    target.physicalHp = target.maximumPhysicalHp * (total > 0.0 ? weighted / total : 0.0);
    target.alive = target.physicalHp > 0.0 && target.soulHp > 0.0;
    (void)maximum;
}

double CombatEngine::incomingPhysical(const terra::core::Combatant& attacker, double base) const {
    return std::max(0.0, base + attacker.strength);
}

double CombatEngine::evadeChance(const terra::core::Combatant& defender,
                                 const terra::core::Combatant& attacker) const {
    const double dexRatio = defender.dexterity / std::max(0.01, attacker.dexterity);
    const double span = std::max(0.001, 1.0 - balance_.combat.evadeMinimumDexRatio);
    return std::clamp((dexRatio - balance_.combat.evadeMinimumDexRatio) / span *
        balance_.combat.evadeMaximumChance, 0.0, balance_.combat.evadeMaximumChance);
}

double CombatEngine::parryChance(const terra::core::Combatant& defender,
                                 const terra::core::Combatant& attacker) const {
    const double dexRatio = defender.dexterity / std::max(0.01, attacker.dexterity);
    const double strengthRatio = defender.strength / std::max(0.01, attacker.strength);
    if (dexRatio < balance_.combat.parryMinimumDexRatio ||
        strengthRatio < balance_.combat.parryMinimumStrengthRatio)
        return 0.0;

    // Parry scales from the weaker of the two qualifying ratios:
    // 80% Dex / 70% Str -> 20%, 100% / 100% -> 40%, 200% / 200% -> 60%.
    const double effective = std::min(dexRatio, strengthRatio);
    const double floorRatio = balance_.combat.parryFloorRatio;
    const double midRatio = balance_.combat.parryMidRatio;
    const double maxRatio = balance_.combat.parryMaxRatio;
    if (effective <= midRatio) {
        const double span = std::max(0.001, midRatio - floorRatio);
        const double t = std::clamp((effective - floorRatio) / span, 0.0, 1.0);
        return balance_.combat.parryChanceFloor +
            (balance_.combat.parryChanceMid - balance_.combat.parryChanceFloor) * t;
    }
    const double span = std::max(0.001, maxRatio - midRatio);
    const double t = std::clamp((effective - midRatio) / span, 0.0, 1.0);
    return balance_.combat.parryChanceMid +
        (balance_.combat.parryChanceMax - balance_.combat.parryChanceMid) * t;
}

void CombatEngine::onAttackLanded(terra::core::Combatant& attacker, terra::core::Combatant& defender) {
    attacker.momentum = std::max(0.0, attacker.momentum - balance_.combat.momentumAttackDecay +
        balance_.combat.momentumAttackerGain);
    defender.momentum = std::max(0.0, defender.momentum - balance_.combat.momentumDefenseLoss);
}

void CombatEngine::onDefenseSucceeded(terra::core::Combatant& defender, double gain) {
    defender.momentum += gain;
}

terra::core::CombatResult CombatEngine::resolveAttack(terra::core::Combatant& attacker,
        terra::core::Combatant& defender, terra::core::CombatAction,
        double basePhysicalDamage, double baseSoulDamage, double damageScale) {
    if (!attacker.alive || !defender.alive) return {"Combatant is already defeated.", 0, 0, true, false};
    if (attacker.staggeredTurns > 0) {
        --attacker.staggeredTurns;
        return {attacker.name + " is staggered and cannot attack.", 0, 0, false, false};
    }
    const double momentumBonus = std::clamp(attacker.momentum, 0.0, balance_.combat.momentumCap) *
        balance_.combat.momentumPerPoint;
    const double physical = std::max(0.0, basePhysicalDamage + attacker.strength - defender.bodyDefense) *
        std::clamp(damageScale, 0.0, 1.0) * (1.0 + momentumBonus);
    const double soul = std::max(0.0, baseSoulDamage - defender.soulDefense) *
        std::clamp(damageScale, 0.0, 1.0) * (1.0 + momentumBonus);
    applyDamage(defender, physical, soul, attacker.targetAnatomy);
    if (physical > 0.0 || soul > 0.0) onAttackLanded(attacker, defender);
    else onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
    return {defender.alive ? "Attack resolved." : defender.name + " is defeated.", physical, soul,
            !defender.alive, false, physical > 0.0 || soul > 0.0, true, false};
}

bool CombatEngine::canCatchFleeing(const terra::core::Combatant& runner,
                                   const terra::core::Combatant& pursuer) const {
    const double runnerSpeed = runner.speed + runner.momentum;
    const double pursuerSpeed = pursuer.speed + pursuer.momentum;
    return runnerSpeed < pursuerSpeed * balance_.combat.fleeUncatchableSpeedRatio;
}

double CombatEngine::fleeCatchChance(const terra::core::Combatant& runner,
                                     const terra::core::Combatant& pursuer) const {
    const double runnerSpeed = std::max(0.0, runner.speed + runner.momentum);
    const double pursuerSpeed = std::max(0.0, pursuer.speed + pursuer.momentum);
    const double denominator = std::max(balance_.combat.fleeCatchSpeedFloor, runnerSpeed + pursuerSpeed);
    return std::clamp(pursuerSpeed / denominator, balance_.combat.fleeCatchChanceFloor, 1.0);
}

terra::core::CombatResult CombatEngine::resolveFleeCatch(terra::core::Combatant& runner,
                                                          terra::core::Combatant& pursuer) {
    if (!canCatchFleeing(runner, pursuer))
        return {runner.name + " is too fast to catch and escapes.", 0, 0, true, true};
    if (!check(fleeCatchChance(runner, pursuer)))
        return {runner.name + " slips away and escapes.", 0, 0, true, true};

    const double hit = std::max(0.0,
        pursuer.strength * balance_.combat.fleeCaughtCriticalMultiplier - runner.bodyDefense);
    applyDamage(runner, hit, 0.0, "torso");
    return {runner.alive ? "Caught: guaranteed critical hit; the fight resumes with a new round."
                         : runner.name + " is defeated while fleeing.", hit, 0, !runner.alive, false};
}

terra::core::CombatResult CombatEngine::useOffensiveSkill(terra::core::Combatant& attacker,
        terra::core::Combatant& defender, const terra::core::CombatSkill& skill,
        terra::core::CombatAction reaction, double damageScale) {
    if (skill.defensive || !canAfford(attacker, skill))
        return {"Skill unavailable: wrong type or insufficient resources.", 0, 0, false, false};
    spendSkillCost(attacker, skill);
    return resolveAttack(attacker, defender, reaction, skill.physicalDamage, skill.soulDamage, damageScale);
}

bool CombatEngine::canAfford(const terra::core::Combatant& user, const terra::core::CombatSkill& skill) const {
    if (!user.sharedCurrentQi) return false;
    return *user.sharedCurrentQi >= skill.qiCost && user.physicalStamina >= skill.staminaCost;
}

bool CombatEngine::spendSkillCost(terra::core::Combatant& user, const terra::core::CombatSkill& skill) {
    if (!canAfford(user, skill)) return false;
    *user.sharedCurrentQi -= skill.qiCost;
    user.physicalStamina -= skill.staminaCost;
    return true;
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
    const double scale = std::clamp(damageScale, 0.0, 1.0) *
        (1.0 + std::clamp(attacker.momentum, 0.0, balance_.combat.momentumCap) * balance_.combat.momentumPerPoint);
    const double physical = std::max(0.0,
        attack.physicalDamage + attacker.strength - defender.bodyDefense - defense.physicalDefense) * scale;
    const double soul = std::max(0.0,
        attack.soulDamage - defender.soulDefense - defense.soulDefense) * scale;
    applyDamage(defender, physical, soul, attacker.targetAnatomy);
    if (physical > 0.0 || soul > 0.0) onAttackLanded(attacker, defender);
    else onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
    return {defender.alive ? defense.name + " absorbs the attack." : defender.name + " is defeated.",
            physical, soul, !defender.alive, false, physical > 0.0 || soul > 0.0, true, true};
}

terra::core::CombatResult CombatEngine::useDefensiveSkill(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, const terra::core::CombatSkill& skill,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    if (!skill.defensive || !defender.sharedCurrentQi || *defender.sharedCurrentQi < skill.qiCost ||
        defender.physicalStamina < skill.staminaCost)
        return {"Defense unavailable: wrong type or insufficient resources.", 0, 0, false, false};
    *defender.sharedCurrentQi -= skill.qiCost;
    defender.physicalStamina -= skill.staminaCost;
    const double physical = std::max(0.0,
        incomingPhysical(attacker, incomingPhysicalDamage) - defender.bodyDefense - skill.physicalDefense);
    const double soul = std::max(0.0, incomingSoulDamage - defender.soulDefense - skill.soulDefense);
    applyDamage(defender, physical, soul, "torso");
    if (physical > 0.0 || soul > 0.0) onAttackLanded(attacker, defender);
    else onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
    return {defender.alive ? skill.name + " mitigates the incoming attack."
                           : defender.name + " is defeated.", physical, soul, !defender.alive, false,
            physical <= 0.0 && soul <= 0.0, false, true};
}

terra::core::CombatResult CombatEngine::useQuickDefense(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, const terra::core::CombatSkill& skill,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    if (!skill.defensive) return {"Quick Defense requires a learned defensive skill.", 0, 0, false, false};
    if (!defender.sharedCurrentQi || *defender.sharedCurrentQi < skill.qiCost ||
        defender.physicalStamina < skill.staminaCost)
        return {"Quick Defense failed: insufficient Qi or stamina.", 0, 0, false, false};
    *defender.sharedCurrentQi -= skill.qiCost;
    defender.physicalStamina -= skill.staminaCost;
    const double dexRatio = defender.dexterity / std::max(0.01, attacker.dexterity);
    if (dexRatio < skill.quickDefenseAttributeRequirement) {
        auto failed = performBasicDefense(defender, incomingPhysical(attacker, incomingPhysicalDamage), incomingSoulDamage);
        if (failed.physicalDamage > 0.0 || failed.soulDamage > 0.0) onAttackLanded(attacker, defender);
        else onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
        failed.succeeded = false;
        failed.attackConnected = true;
        failed.defenseApplied = false;
        failed.message = "Quick Defense failed its Dexterity check; " + failed.message;
        return failed;
    }
    const double physical = std::max(0.0,
        incomingPhysical(attacker, incomingPhysicalDamage) - defender.bodyDefense -
        skill.physicalDefense * balance_.combat.quickDefenseEffectiveness);
    const double soul = std::max(0.0,
        incomingSoulDamage - defender.soulDefense - skill.soulDefense * balance_.combat.quickDefenseEffectiveness);
    applyDamage(defender, physical, soul, "torso");
    onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
    return {defender.alive ? "Quick Defense succeeded using " + skill.name + " at half strength."
                           : defender.name + " is defeated.", physical, soul, !defender.alive, false, true,
            true, true};
}

double CombatEngine::restoreQiAfterRound(terra::core::Combatant& fighter, double maximumQi) {
    if (!fighter.sharedCurrentQi || maximumQi <= 0.0) return 0.0;
    const double before = *fighter.sharedCurrentQi;
    *fighter.sharedCurrentQi = std::clamp(before + std::max(0.0, fighter.qiRecoveryPerRound), 0.0, maximumQi);
    return *fighter.sharedCurrentQi - before;
}

double CombatEngine::restoreStaminaAfterRound(terra::core::Combatant& fighter, bool defenseVsDefense) {
    if (fighter.maximumPhysicalStamina <= 0.0) return 0.0;
    const double bonus = defenseVsDefense ? balance_.combat.defenseVsDefenseStaminaBonus : 0.0;
    const double amount = fighter.maximumPhysicalStamina *
        std::max(0.0, balance_.combat.staminaRecoveryFraction) * (1.0 + bonus);
    const double before = fighter.physicalStamina;
    fighter.physicalStamina = std::clamp(before + amount, 0.0, fighter.maximumPhysicalStamina);
    return fighter.physicalStamina - before;
}

terra::core::CombatResult CombatEngine::performBasicDefense(terra::core::Combatant& defender,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    const double physical = std::max(0.0, incomingPhysicalDamage - defender.bodyDefense);
    const double soul = std::max(0.0, incomingSoulDamage - defender.soulDefense);
    applyDamage(defender, physical, soul, "torso");
    return {defender.alive ? "Basic defense takes the full attack against natural defenses."
                           : defender.name + " is defeated.", physical, soul, !defender.alive, false, false,
            true, false};
}

terra::core::CombatResult CombatEngine::resolveReaction(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, terra::core::CombatAction reaction, double physical, double soul) {
    const double rawPhysical = incomingPhysical(attacker, physical);
    const auto settleBasic = [&](terra::core::CombatResult result) {
        if (result.physicalDamage > 0.0 || result.soulDamage > 0.0)
            onAttackLanded(attacker, defender);
        else
            onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
        result.succeeded = result.physicalDamage <= 0.0 && result.soulDamage <= 0.0;
        return result;
    };

    if (reaction == terra::core::CombatAction::Endure || reaction == terra::core::CombatAction::Defend)
        return settleBasic(performBasicDefense(defender, rawPhysical, soul));

    const double chance = evadeChance(defender, attacker);
    if (reaction == terra::core::CombatAction::Evade) {
        if (check(chance)) {
            const double takenPhysical = std::max(0.0, rawPhysical - defender.bodyDefense) *
                balance_.combat.evadeDamageFraction;
            const double takenSoul = std::max(0.0, soul - defender.soulDefense) *
                balance_.combat.evadeDamageFraction;
            applyDamage(defender, takenPhysical, takenSoul, "torso");
            onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
            const int avoided = static_cast<int>(std::round((1.0 - balance_.combat.evadeDamageFraction) * 100.0));
            return {"Evade succeeded; " + std::to_string(avoided) + "% of the post-defense damage was avoided.",
                    takenPhysical, takenSoul, !defender.alive, false, true};
        }
        auto failed = performBasicDefense(defender, rawPhysical, soul);
        onAttackLanded(attacker, defender);
        failed.succeeded = false;
        failed.message = "Evade failed: the incoming attack was not avoided. " + failed.message;
        return failed;
    }
    if (reaction == terra::core::CombatAction::Parry) {
        const double strengthRatio = defender.strength / std::max(0.01, attacker.strength);
        if (chance <= 0.0 || strengthRatio < balance_.combat.parryMinimumStrengthRatio ||
            defender.dexterity / std::max(0.01, attacker.dexterity) < balance_.combat.parryMinimumDexRatio ||
            !check(chance)) {
            auto failed = performBasicDefense(defender, rawPhysical, soul);
            onAttackLanded(attacker, defender);
            failed.succeeded = false;
            failed.message = "Parry failed: the Dexterity/Strength requirement or success roll was not met. " + failed.message;
            return failed;
        }
        const double takenPhysical = std::max(0.0, rawPhysical - defender.bodyDefense) *
            balance_.combat.parryDamageFraction;
        const double takenSoul = std::max(0.0, soul - defender.soulDefense) *
            balance_.combat.parryDamageFraction;
        applyDamage(defender, takenPhysical, takenSoul, "torso");
        onDefenseSucceeded(defender, balance_.combat.parryMomentumGain);
        return {defender.alive ? "Parry succeeded; momentum surged for the next exchange."
                               : defender.name + " is defeated.", takenPhysical, takenSoul,
                !defender.alive, false, true, true, false};
    }
    if (reaction == terra::core::CombatAction::QuickDefense)
        return {"Choose a learned defensive technique for Quick Defense.", 0, 0, false, false, false};
    return settleBasic(performBasicDefense(defender, rawPhysical, soul));
}

terra::core::CombatResult CombatEngine::reactToAttack(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, terra::core::CombatAction reaction,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    return resolveReaction(defender, attacker, reaction, incomingPhysicalDamage, incomingSoulDamage);
}

double CombatEngine::slowerAttackDamageScale(const terra::core::Combatant& faster,
                                             const terra::core::Combatant& slower) {
    if (faster.speed + faster.momentum >=
        balance_.combat.staggerSpeedRatio * std::max(0.01, slower.speed + slower.momentum)) return 0.0;
    const double strengthRatio = slower.strength / std::max(0.01, faster.strength);
    if (strengthRatio < balance_.combat.staggerStrengthRatio) return 0.0;
    const double span = std::max(0.001, 2.0 - balance_.combat.staggerStrengthRatio);
    return std::clamp(balance_.combat.staggerMinimumScale +
        (strengthRatio - balance_.combat.staggerStrengthRatio) *
        (balance_.combat.staggerMaximumScale - balance_.combat.staggerMinimumScale) / span,
        balance_.combat.staggerMinimumScale, balance_.combat.staggerMaximumScale);
}

} // namespace terra::systems
