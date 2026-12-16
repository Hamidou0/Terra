#include "CombatEngine.h"

#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>
#include <vector>

namespace terra::systems {
namespace {
bool check(core::SeededRng& rng, double chance) {
    return std::bernoulli_distribution(std::clamp(chance, 0.0, 1.0))(rng);
}

void appendTargetFallback(std::string& message, const DamageApplication& damage,
                          const std::string& requested) {
    if (damage.fallback)
        message += " Requested target " + requested + " was unavailable; struck " + damage.node +
            " instead.";
    if (damage.spillAmount > 0.0 && !damage.spillNode.empty())
        message += " Spillover wounds the " + damage.spillNode + ".";
}
}

DamageApplication CombatEngine::applyDamage(terra::core::Combatant& target, double physical,
                                             double soul, const std::string& anatomyNode) {
    DamageApplication result;
    if (target.anatomyHealth.empty()) {
        target.anatomyHealth = {{"head", 100.0}, {"torso", 100.0}, {"arm", 100.0}, {"leg", 100.0}};
        target.anatomyMaximumHealth = target.anatomyHealth;
        target.anatomyWeights = {{"head", 2.0}, {"torso", 1.0}, {"arm", 0.5}, {"leg", 0.5}};
        target.anatomySoulNodes = {{"head", false}, {"torso", false}, {"arm", false}, {"leg", false}};
        target.anatomyCritical = {{"head", true}, {"torso", false}, {"arm", false}, {"leg", false}};
        target.anatomyTargetingFactor = {{"head", 0.5}, {"torso", 1.0}, {"arm", 1.0}, {"leg", 1.0}};
        target.anatomyTargetDamageMultiplier = {{"head", 1.2}, {"torso", 1.0}, {"arm", 1.0}, {"leg", 1.0}};
        target.anatomyTargetHitChance = {{"head", 0.15}, {"torso", 0.20}, {"arm", 1.0}, {"leg", 1.0}};
        target.anatomyTargetSpeedMultiplier = {{"head", 0.65}, {"torso", 0.75}, {"arm", 1.0}, {"leg", 1.0}};
        target.anatomyNames = {{"head", "Head"}, {"torso", "Torso"}, {"arm", "Arm"}, {"leg", "Leg"}};
    }

    std::string node = anatomyNode;
    if (!validAnatomyTarget(target, node)) {
        node = deterministicAnatomyTarget(target);
        result.fallback = true;
    }
    result.node = node;
    const double targetMultiplier = target.anatomyTargetDamageMultiplier.contains(node)
        ? std::max(0.0, target.anatomyTargetDamageMultiplier.at(node)) : 1.0;
    const double prePhysical = std::max(0.0, physical) * targetMultiplier;
    const double preSoul = std::max(0.0, soul) * targetMultiplier;
    result.targetMultiplier = targetMultiplier;
    result.physicalBeforeArmor = prePhysical;
    result.soulBeforeArmor = preSoul;
    double appliedPhysical = prePhysical;
    double appliedSoul = preSoul;
    if (!target.armorLayers.empty()) {
        target.armorPhysicalReductionPercent = 0.0;
        target.armorPhysicalAbsorptionCap = 0.0;
        target.armorSoulReductionPercent = 0.0;
        target.armorSoulAbsorptionCap = 0.0;
        target.armorFlatPhysicalDefense = 0.0;
        target.armorFlatSoulDefense = 0.0;
        target.armorDurability = 0;
        target.armorMaximumDurability = 0;
        for (const auto& layer : target.armorLayers) {
            if (layer.durability <= 0) continue;
            target.armorPhysicalReductionPercent += layer.physicalReductionPercent;
            target.armorPhysicalAbsorptionCap += layer.physicalAbsorptionCap;
            target.armorSoulReductionPercent += layer.soulReductionPercent;
            target.armorSoulAbsorptionCap += layer.soulAbsorptionCap;
            target.armorFlatPhysicalDefense += layer.physicalFlatDefense;
            target.armorFlatSoulDefense += layer.soulFlatDefense;
            target.armorDurability = std::max(target.armorDurability, layer.durability);
            target.armorMaximumDurability = std::max(target.armorMaximumDurability,
                layer.maximumDurability);
        }
        target.armorPhysicalReductionPercent = std::clamp(
            target.armorPhysicalReductionPercent, 0.0, 0.95);
        target.armorSoulReductionPercent = std::clamp(target.armorSoulReductionPercent, 0.0, 0.95);
    }
    if (target.armorDurability > 0) {
        const auto mitigate = [](double damage, double percent, double cap) {
            if (damage <= 0.0 || percent <= 0.0 || cap <= 0.0) return damage;
            const double reduction = std::min(damage * std::clamp(percent, 0.0, 1.0), cap);
            return std::max(0.0, damage - reduction);
        };
        appliedPhysical = mitigate(prePhysical, target.armorPhysicalReductionPercent,
            target.armorPhysicalAbsorptionCap);
        appliedSoul = mitigate(preSoul, target.armorSoulReductionPercent,
            target.armorSoulAbsorptionCap);
    }

    int armorDurabilityLost = 0;
    std::string armorSlots;
    const auto damageArmorLayer = [&target, &armorDurabilityLost, &armorSlots](
            double damage, bool soulDamage) {
        terra::core::CombatArmorLayer* best = nullptr;
        double bestCap = 0.0;
        for (auto& layer : target.armorLayers) {
            if (layer.durability <= 0) continue;
            const double cap = soulDamage ? layer.soulAbsorptionCap : layer.physicalAbsorptionCap;
            if (cap > bestCap) {
                best = &layer;
                bestCap = cap;
            }
        }
        if (!best || bestCap <= 0.0 || damage <= 0.0) return;
        int lost = 1;
        if (damage >= bestCap * 2.0) lost = std::max(1, best->durability);
        best->durability = std::max(0, best->durability - lost);
        target.pendingArmorDurabilityLossBySlot[best->slot] += lost;
        armorDurabilityLost += lost;
        if (armorSlots.find(best->slot) == std::string::npos) {
            if (!armorSlots.empty()) armorSlots += ", ";
            armorSlots += best->slot;
        }
    };
    if (!target.armorLayers.empty()) {
        damageArmorLayer(prePhysical, false);
        damageArmorLayer(preSoul, true);
        target.armorFlatPhysicalDefense = 0.0;
        target.armorFlatSoulDefense = 0.0;
        for (const auto& layer : target.armorLayers) {
            if (layer.durability <= 0) continue;
            target.armorFlatPhysicalDefense += layer.physicalFlatDefense;
            target.armorFlatSoulDefense += layer.soulFlatDefense;
        }
    } else if (target.armorDurability > 0) {
        if (prePhysical >= target.armorPhysicalAbsorptionCap * 2.0 ||
            preSoul >= target.armorSoulAbsorptionCap * 2.0) {
            armorDurabilityLost = target.armorDurability;
            target.armorDurability = 0;
            target.pendingArmorDurabilityLoss = std::max(target.pendingArmorDurabilityLoss,
                target.armorMaximumDurability);
        } else if (prePhysical > 0.0 || preSoul > 0.0) {
            armorDurabilityLost = 1;
            ++target.pendingArmorDurabilityLoss;
        }
    }
    result.physicalAbsorbed = std::max(0.0, prePhysical - appliedPhysical);
    result.soulAbsorbed = std::max(0.0, preSoul - appliedSoul);
    result.armorDurabilityLost = armorDurabilityLost;
    result.armorSlots = armorSlots;
    target.soulHp = std::clamp(target.soulHp - appliedSoul, 0.0, target.maximumSoulHp);
    result.physicalApplied = std::max(0.0, appliedPhysical);
    result.soulApplied = std::max(0.0, appliedSoul);
    const double torsoFracBefore = node == "torso" ? nodeCondition(target, "torso") : 1.0;
    if (!node.empty())
        target.anatomyHealth[node] = std::max(0.0, target.anatomyHealth[node] - result.physicalApplied);

    // Torso hits spill into the organs behind it: possible at high torso health,
    // certain below the configured threshold, and worse as the torso fails.
    if (node == "torso" && result.physicalApplied > 0.0) {
        const double torsoFrac = torsoFracBefore;
        const double threshold = std::clamp(balance_.combat.torsoSpilloverThreshold, 0.0, 1.0);
        const bool guaranteed = torsoFrac < threshold;
        const double chance = guaranteed ? 1.0
            : std::clamp((1.0 - torsoFrac) * balance_.combat.torsoSpilloverChanceScale, 0.0, 1.0);
        if (check(rngRef(), chance)) {
            const bool preferHeart = check(rngRef(), 0.5);
            const std::string first = preferHeart ? "heart" : "lungs";
            const std::string second = preferHeart ? "lungs" : "heart";
            const auto organViable = [&target](const std::string& id) {
                const auto found = target.anatomyHealth.find(id);
                return found != target.anatomyHealth.end() && found->second > 0.0;
            };
            std::string organ = organViable(first) ? first
                                : (organViable(second) ? second : std::string{});
            if (target.anatomyHealth.contains(organ)) {
                const double fraction = guaranteed && threshold > 0.0
                    ? balance_.combat.torsoSpilloverMinFraction +
                        (balance_.combat.torsoSpilloverMaxFraction -
                            balance_.combat.torsoSpilloverMinFraction) *
                        std::clamp((threshold - torsoFrac) / threshold, 0.0, 1.0)
                    : balance_.combat.torsoSpilloverMinFraction;
                result.spillAmount = result.physicalApplied * std::max(0.0, fraction);
                result.spillNode = organ;
                target.anatomyHealth[organ] =
                    std::max(0.0, target.anatomyHealth[organ] - result.spillAmount);
            }
        }
    }

    for (const auto& [id, health] : target.anatomyHealth) {
        if (health <= 0.0 &&
            !(target.anatomySoulNodes.contains(id) && target.anatomySoulNodes.at(id)))
            target.anatomyDismembered[id] = true;
    }
    const double fraction = combatantPhysicalFraction(target);
    target.physicalHp =
        std::clamp(target.maximumPhysicalHp * fraction, 0.0, target.maximumPhysicalHp);
    target.alive = target.physicalHp > 0.0 && target.soulHp > 0.0;
    return result;
}

std::string CombatEngine::recommendedAnatomyTarget(const terra::core::Combatant& target) const {
    std::string best;
    double bestScore = -1.0;
    double bestWeight = -1.0;
    std::vector<std::string> physical;
    for (const auto& [id, health] : target.anatomyHealth) {
        (void)health;
        if (validAnatomyTarget(target, id)) physical.push_back(id);
    }
    std::sort(physical.begin(), physical.end());
    for (const auto& id : physical) {
        const double factor = target.anatomyTargetingFactor.contains(id)
            ? target.anatomyTargetingFactor.at(id) : 1.0;
        const double weight = target.anatomyWeights.contains(id) ? target.anatomyWeights.at(id) : 1.0;
        if (factor > bestScore + 1.0e-9 ||
            (std::abs(factor - bestScore) <= 1.0e-9 && weight > bestWeight)) {
            best = id;
            bestScore = factor;
            bestWeight = weight;
        }
    }
    return best;
}

void CombatEngine::seedRandom(unsigned int seed) {
    rngRef().state = 0x9E3779B97F4A7C15ull ^
        (static_cast<std::uint64_t>(seed) + 0x9E3779B97F4A7C15ull);
}

double CombatEngine::targetingSpeedMultiplier(const terra::core::Combatant& target,
                                              const std::string& nodeId) const {
    const auto found = target.anatomyTargetSpeedMultiplier.find(nodeId);
    return found == target.anatomyTargetSpeedMultiplier.end()
        ? 1.0 : std::max(0.0, found->second);
}

double CombatEngine::targetedHitChance(const terra::core::Combatant& attacker,
                                       const terra::core::Combatant& defender,
                                       const std::string& nodeId) const {
    const auto found = defender.anatomyTargetHitChance.find(nodeId);
    const double base = found == defender.anatomyTargetHitChance.end()
        ? 1.0 : std::clamp(found->second, 0.0, 1.0);
    const bool protectedOrgan = defender.anatomyProtectedByTorso.contains(nodeId) &&
        defender.anatomyProtectedByTorso.at(nodeId);
    if (base >= 1.0 && !protectedOrgan) return 1.0;
    double chance = base;
    if (protectedOrgan) {
        const double torso = nodeCondition(defender, "torso");
        chance = balance_.combat.internalBaseHitChance +
            (1.0 - torso) * balance_.combat.internalExposureChanceScale;
    }
    const double ratio = meanCombatantOutput(attacker, false) /
        std::max(0.01, meanCombatantOutput(defender, false));
    chance += (ratio - 1.0) * balance_.combat.targetedDexterityChanceScale;
    chance += (1.0 - armsCondition(defender)) * balance_.combat.armExposureChanceScale;
    const auto bonus = attacker.activeTargetingBonuses.find(nodeId);
    if (bonus != attacker.activeTargetingBonuses.end()) chance += bonus->second;
    return std::clamp(chance, 0.0, 1.0);
}

std::string CombatEngine::anatomyName(const terra::core::Combatant& target,
                                      const std::string& nodeId) const {
    const auto found = target.anatomyNames.find(nodeId);
    return found == target.anatomyNames.end() ? nodeId : found->second;
}

std::string CombatEngine::resolveTargetedNode(terra::core::Combatant& attacker,
                                              const terra::core::Combatant& defender,
                                              const std::string& requested,
                                              bool& redirected) const {
    redirected = false;
    if (!defender.anatomyHealth.contains(requested)) return requested;
    if (defender.anatomyHealth.at(requested) <= 0.0) {
        // Destroyed/dismembered target: redirect to a healthy physical part.
        const std::string fallback = deterministicAnatomyTarget(defender);
        if (fallback.empty()) return requested;
        redirected = true;
        return fallback;
    }
    if (check(rngRef(), targetedHitChance(attacker, defender, requested))) return requested;
    std::string arm;
    if (validAnatomyTarget(defender, "right_arm")) arm = "right_arm";
    else if (validAnatomyTarget(defender, "left_arm")) arm = "left_arm";
    else arm = deterministicAnatomyTarget(defender);
    if (arm.empty()) return requested;
    redirected = true;
    return arm;
}

double CombatEngine::totalBodyDefense(const terra::core::Combatant& target) const {
    const double poise = std::min(target.consecutiveDefenses,
        std::max(0, balance_.combat.consecutiveDefenseMaxTurns)) *
        balance_.combat.consecutiveDefenseBonusPerTurn;
    return target.bodyDefense + target.armorFlatPhysicalDefense + poise;
}

double CombatEngine::totalSoulDefense(const terra::core::Combatant& target) const {
    const double poise = std::min(target.consecutiveDefenses,
        std::max(0, balance_.combat.consecutiveDefenseMaxTurns)) *
        balance_.combat.consecutiveDefenseBonusPerTurn;
    return target.soulDefense + target.armorFlatSoulDefense +
        target.specialSoulDefenseBonus + poise;
}

double CombatEngine::nodeCondition(const terra::core::Combatant& target,
                                   const std::string& nodeId) const {
    const auto health = target.anatomyHealth.find(nodeId);
    if (health == target.anatomyHealth.end()) return 1.0;
    const auto maximum = target.anatomyMaximumHealth.find(nodeId);
    const double maxHealth = maximum == target.anatomyMaximumHealth.end()
        ? 100.0 : std::max(0.001, maximum->second);
    return std::clamp(health->second / maxHealth, 0.0, 1.0);
}

double CombatEngine::armsCondition(const terra::core::Combatant& target) const {
    return (nodeCondition(target, "left_arm") + nodeCondition(target, "right_arm")) * 0.5;
}

double CombatEngine::legsCondition(const terra::core::Combatant& target) const {
    return (nodeCondition(target, "left_leg") + nodeCondition(target, "right_leg")) * 0.5;
}

double CombatEngine::elementalDamageMultiplier(const terra::core::Combatant& target,
                                               const std::string& elementId) const {
    if (elementId.empty()) return 1.0;
    const auto found = target.elementalResistance.find(elementId);
    if (found == target.elementalResistance.end()) return 1.0;
    return std::clamp(1.0 - found->second * balance_.combat.elementResistanceScale,
        balance_.combat.elementMinimumDamageMultiplier, 1.0);
}

bool CombatEngine::validAnatomyTarget(const terra::core::Combatant& target,
                                      const std::string& nodeId) const {
    // Legacy/synthetic combatants without anatomy are initialized to the
    // standard fallback map by applyDamage; "torso" exists in that map.
    if (target.anatomyHealth.empty()) return nodeId == "torso" || nodeId == "head" ||
        nodeId == "arm" || nodeId == "leg";
    if (!target.anatomyHealth.contains(nodeId)) return false;
    if (target.anatomySoulNodes.contains(nodeId) && target.anatomySoulNodes.at(nodeId)) return false;
    // Dismembered (0 HP) parts are never valid targets.
    if (target.anatomyHealth.at(nodeId) <= 0.0) return false;
    return true;
}

std::string CombatEngine::deterministicAnatomyTarget(const terra::core::Combatant& target) const {
    if (validAnatomyTarget(target, "torso")) return "torso";
    if (validAnatomyTarget(target, "heart")) return "heart";
    std::vector<std::string> physical;
    for (const auto& [id, health] : target.anatomyHealth) {
        (void)health;
        if (validAnatomyTarget(target, id)) physical.push_back(id);
    }
    std::sort(physical.begin(), physical.end());
    return physical.empty() ? std::string{} : physical.front();
}

double CombatEngine::incomingPhysical(const terra::core::Combatant& attacker, double base) const {
    (void)attacker;
    // Weighted part output is already folded into skill damage by
    // TechniqueProgressionEngine/EquipmentEngine; no flat strength add.
    return std::max(0.0, base);
}

double CombatEngine::evadeChance(const terra::core::Combatant& defender,
                                 const terra::core::Combatant& attacker) const {
    const double dexRatio = meanCombatantOutput(defender, false) /
        std::max(0.01, meanCombatantOutput(attacker, false));
    const double span = std::max(0.001, 1.0 - balance_.combat.evadeMinimumDexRatio);
    const double raw = std::clamp((dexRatio - balance_.combat.evadeMinimumDexRatio) / span *
        balance_.combat.evadeMaximumChance, 0.0, balance_.combat.evadeMaximumChance);
    return std::clamp(raw * legsCondition(defender) + defender.specialEvadeBonus, 0.0, 1.0);
}

double CombatEngine::parryChance(const terra::core::Combatant& defender,
                                 const terra::core::Combatant& attacker) const {
    const double dexRatio = meanCombatantOutput(defender, false) /
        std::max(0.01, meanCombatantOutput(attacker, false));
    const double strengthRatio = meanCombatantOutput(defender, true) /
        std::max(0.01, meanCombatantOutput(attacker, true));
    if (dexRatio < balance_.combat.parryMinimumDexRatio ||
        strengthRatio < balance_.combat.parryMinimumStrengthRatio)
        return 0.0;
    const double limbFactor = armsCondition(defender);

    // Parry scales from the weaker of the two qualifying ratios:
    // 80% Dex / 70% Str -> 20%, 100% / 100% -> 40%, 200% / 200% -> 60%.
    const double effective = std::min(dexRatio, strengthRatio);
    const double floorRatio = balance_.combat.parryFloorRatio;
    const double midRatio = balance_.combat.parryMidRatio;
    const double maxRatio = balance_.combat.parryMaxRatio;
    if (effective <= midRatio) {
        const double span = std::max(0.001, midRatio - floorRatio);
        const double t = std::clamp((effective - floorRatio) / span, 0.0, 1.0);
        return (balance_.combat.parryChanceFloor +
            (balance_.combat.parryChanceMid - balance_.combat.parryChanceFloor) * t) * limbFactor +
            defender.specialParryBonus * limbFactor;
    }
    const double span = std::max(0.001, maxRatio - midRatio);
    const double t = std::clamp((effective - midRatio) / span, 0.0, 1.0);
    return (balance_.combat.parryChanceMid +
        (balance_.combat.parryChanceMax - balance_.combat.parryChanceMid) * t) * limbFactor +
        defender.specialParryBonus * limbFactor;
}

void CombatEngine::onAttackLanded(terra::core::Combatant& attacker, terra::core::Combatant& defender) {
    const double attackerBefore = attacker.momentum;
    const double defenderBefore = defender.momentum;
    attacker.momentum = std::max(0.0, attacker.momentum - balance_.combat.momentumAttackDecay +
        balance_.combat.momentumAttackerGain);
    defender.momentum = std::max(0.0, defender.momentum - balance_.combat.momentumDefenseLoss);
    const auto trackFlip = [this](terra::core::Combatant& fighter, double delta) {
        if (delta == 0.0) return;
        if (fighter.lastMomentumDelta != 0.0 &&
            (delta > 0.0) != (fighter.lastMomentumDelta > 0.0))
            fighter.momentumFlipStreak = std::min(
                std::max(0, balance_.combat.momentumFlipMaxStreak),
                fighter.momentumFlipStreak + 1);
        fighter.lastMomentumDelta = delta;
    };
    trackFlip(attacker, attacker.momentum - attackerBefore);
    trackFlip(defender, defender.momentum - defenderBefore);
    attacker.consecutiveDefenses = 0;
    defender.consecutiveDefenses = 0;
}

void CombatEngine::onDefenseSucceeded(terra::core::Combatant& defender, double gain) {
    defender.momentum += gain;
    if (gain != 0.0) {
        if (defender.lastMomentumDelta != 0.0 &&
            (gain > 0.0) != (defender.lastMomentumDelta > 0.0))
            defender.momentumFlipStreak = std::min(
                std::max(0, balance_.combat.momentumFlipMaxStreak),
                defender.momentumFlipStreak + 1);
        defender.lastMomentumDelta = gain;
    }
    defender.consecutiveDefenses += 1;
}

terra::core::CombatResult CombatEngine::resolveAttack(terra::core::Combatant& attacker,
        terra::core::Combatant& defender, terra::core::CombatAction,
        double basePhysicalDamage, double baseSoulDamage, double damageScale,
        const std::string& elementId) {
    if (!attacker.alive || !defender.alive) return {"Combatant is already defeated.", 0, 0, true, false};
    if (!defender.anatomyHealth.empty() &&
        (!defender.anatomyHealth.contains(attacker.targetAnatomy) ||
         (defender.anatomySoulNodes.contains(attacker.targetAnatomy) &&
          defender.anatomySoulNodes.at(attacker.targetAnatomy))))
        return {"Invalid target: " + attacker.targetAnatomy + " is not a physical anatomy node of " +
            defender.name + ".", 0, 0, false, false};
    if (attacker.staggeredTurns > 0) {
        --attacker.staggeredTurns;
        return {attacker.name + " is staggered and cannot attack.", 0, 0, false, false};
    }
    const double momentumBonus = std::clamp(attacker.momentum, 0.0, balance_.combat.momentumCap) *
            balance_.combat.momentumPerPoint +
        std::min(attacker.momentumFlipStreak,
            std::max(0, balance_.combat.momentumFlipMaxStreak)) *
            balance_.combat.momentumFlipBonusPerStreak;
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const double elementMultiplier = elementalDamageMultiplier(defender, elementId);
    const double physical = std::max(0.0, basePhysicalDamage -
        totalBodyDefense(defender)) * std::clamp(damageScale, 0.0, 1.0) *
        (1.0 + momentumBonus) * elementMultiplier;
    const double soul = std::max(0.0, baseSoulDamage - totalSoulDefense(defender)) *
        std::clamp(damageScale, 0.0, 1.0) * (1.0 + momentumBonus) * elementMultiplier;
    const auto damage = applyDamage(defender, physical, soul, actualTarget);
    if (damage.physicalApplied > 0.0 || damage.soulApplied > 0.0) onAttackLanded(attacker, defender);
    else onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
    std::string message = defender.alive ? "Attack resolved." : defender.name + " is defeated.";
    if (redirected)
        message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
            " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
    appendTargetFallback(message, damage, actualTarget);
    std::ostringstream detail;
    detail << "VERBOSE attack: skill base " << basePhysicalDamage << " phys / "
        << baseSoulDamage << " soul | strOut " << meanCombatantOutput(attacker, true)
        << " | -Def " << totalBodyDefense(defender) << " phys / "
        << totalSoulDefense(defender) << " soul | momentum x" << (1.0 + momentumBonus)
        << " | element x" << elementMultiplier
        << " | target " << actualTarget << " dmg x" << damage.targetMultiplier
        << " | pre-armor " << damage.physicalBeforeArmor << " phys / "
        << damage.soulBeforeArmor << " soul"
        << " | armor " << defender.armorPhysicalReductionPercent * 100.0 << "% cap "
        << defender.armorPhysicalAbsorptionCap << " absorbed " << damage.physicalAbsorbed
        << " phys / " << damage.soulAbsorbed << " soul"
        << " | applied " << damage.physicalApplied << " phys / " << damage.soulApplied
        << " soul | durability -" << damage.armorDurabilityLost
        << (damage.armorSlots.empty() ? "" : " (" + damage.armorSlots + ")");
    core::CombatResult result;
    result.message = message;
    result.physicalDamage = damage.physicalApplied;
    result.soulDamage = damage.soulApplied;
    result.combatEnded = !defender.alive;
    result.playerEscaped = false;
    result.succeeded = damage.physicalApplied > 0.0 || damage.soulApplied > 0.0;
    result.attackConnected = true;
    result.defenseApplied = false;
    result.detail = detail.str();
    result.anatomyNode = actualTarget;
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = defender.anatomyCritical.contains(actualTarget) &&
        defender.anatomyCritical.at(actualTarget);
    result.missed = !result.succeeded && defender.alive;
    result.blocked = !result.succeeded && defender.alive;
    result.redirected = redirected;
    result.physicalBeforeArmor = damage.physicalBeforeArmor;
    result.soulBeforeArmor = damage.soulBeforeArmor;
    result.physicalAbsorbed = damage.physicalAbsorbed;
    result.soulAbsorbed = damage.soulAbsorbed;
    return result;
}

bool CombatEngine::canCatchFleeing(const terra::core::Combatant& runner,
                                   const terra::core::Combatant& pursuer) const {
    const double runnerSpeed = (runner.speed + runner.momentum) * legsCondition(runner);
    const double pursuerSpeed = (pursuer.speed + pursuer.momentum) * legsCondition(pursuer);
    return runnerSpeed < pursuerSpeed * balance_.combat.fleeUncatchableSpeedRatio;
}

double CombatEngine::fleeCatchChance(const terra::core::Combatant& runner,
                                     const terra::core::Combatant& pursuer) const {
    const double runnerSpeed = std::max(0.0,
        (runner.speed + runner.momentum) * legsCondition(runner));
    const double pursuerSpeed = std::max(0.0,
        (pursuer.speed + pursuer.momentum) * legsCondition(pursuer));
    const double denominator = std::max(balance_.combat.fleeCatchSpeedFloor, runnerSpeed + pursuerSpeed);
    return std::clamp(pursuerSpeed / denominator, balance_.combat.fleeCatchChanceFloor, 1.0);
}

terra::core::CombatResult CombatEngine::resolveFleeCatch(terra::core::Combatant& runner,
                                                          terra::core::Combatant& pursuer) {
    if (!canCatchFleeing(runner, pursuer))
        return {runner.name + " is too fast to catch and escapes.", 0, 0, true, true};
    if (!check(rngRef(), fleeCatchChance(runner, pursuer)))
        return {runner.name + " slips away and escapes.", 0, 0, true, true};

    const double hit = std::max(0.0,
        meanCombatantOutput(pursuer, true) *
            balance_.combat.fleeCaughtCriticalMultiplier -
        totalBodyDefense(runner));
    const auto damage = applyDamage(runner, hit, 0.0, "torso");
    std::string message = runner.alive
        ? "Caught: guaranteed critical hit; the fight resumes with a new round."
        : runner.name + " is defeated while fleeing.";
    appendTargetFallback(message, damage, "torso");
    core::CombatResult result;
    result.message = message;
    result.physicalDamage = damage.physicalApplied;
    result.soulDamage = damage.soulApplied;
    result.combatEnded = !runner.alive;
    result.playerEscaped = false;
    result.succeeded = true;
    result.attackConnected = damage.physicalApplied > 0.0 || damage.soulApplied > 0.0;
    result.defenseApplied = false;
    result.anatomyNode = "torso";
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = true;
    result.physicalBeforeArmor = damage.physicalBeforeArmor;
    result.soulBeforeArmor = damage.soulBeforeArmor;
    result.physicalAbsorbed = damage.physicalAbsorbed;
    result.soulAbsorbed = damage.soulAbsorbed;
    return result;
}

terra::core::CombatResult CombatEngine::useOffensiveSkill(terra::core::Combatant& attacker,
        terra::core::Combatant& defender, const terra::core::CombatSkill& skill,
        terra::core::CombatAction reaction, double damageScale) {
    if (skill.defensive || !canAfford(attacker, skill))
        return {"Skill unavailable: wrong type or insufficient resources.", 0, 0, false, false};
    if (!skill.anatomyUsable)
        return {skill.anatomyBlockReason.empty() ? "Required anatomy is too injured."
                                                : skill.anatomyBlockReason, 0, 0, false, false};
    if (!defender.anatomyHealth.empty() &&
        (!defender.anatomyHealth.contains(attacker.targetAnatomy) ||
         (defender.anatomySoulNodes.contains(attacker.targetAnatomy) &&
          defender.anatomySoulNodes.at(attacker.targetAnatomy))))
        return {"Invalid target: " + attacker.targetAnatomy + " is not a physical anatomy node of " +
            defender.name + ".", 0, 0, false, false};
    spendSkillCost(attacker, skill);
    attacker.activeTargetingBonuses = skill.targetingBonuses;
    auto result = resolveAttack(attacker, defender, reaction, skill.physicalDamage,
        skill.soulDamage, damageScale, skill.elementId);
    attacker.activeTargetingBonuses.clear();
    return result;
}

bool CombatEngine::canAfford(const terra::core::Combatant& user, const terra::core::CombatSkill& skill) const {
    if (!user.sharedCurrentQi) return false;
    if (skill.divineSenseCost > 0.0 &&
        (!user.sharedDivineSense || *user.sharedDivineSense + 1.0e-9 < skill.divineSenseCost))
        return false;
    return *user.sharedCurrentQi >= skill.qiCost && user.physicalStamina >= skill.staminaCost;
}

bool CombatEngine::spendSkillCost(terra::core::Combatant& user, const terra::core::CombatSkill& skill) {
    if (!canAfford(user, skill)) return false;
    *user.sharedCurrentQi -= skill.qiCost;
    user.physicalStamina -= skill.staminaCost;
    if (skill.divineSenseCost > 0.0 && user.sharedDivineSense)
        *user.sharedDivineSense =
            std::max(0.0, *user.sharedDivineSense - skill.divineSenseCost);
    return true;
}

terra::core::CombatResult CombatEngine::resolveAttackAgainstDefense(terra::core::Combatant& attacker,
        terra::core::Combatant& defender, const terra::core::CombatSkill& attack,
        const terra::core::CombatSkill& defense, double damageScale) {
    if (!attack.anatomyUsable)
        return {attack.anatomyBlockReason.empty() ? "Required anatomy is too injured."
                                                  : attack.anatomyBlockReason, 0, 0, false, false};
    if (!defense.anatomyUsable)
        return {defense.anatomyBlockReason.empty() ? "Required anatomy is too injured."
                                                   : defense.anatomyBlockReason, 0, 0, false, false};
    if (attack.defensive || !defense.defensive || !attacker.sharedCurrentQi || !defender.sharedCurrentQi ||
        *attacker.sharedCurrentQi < attack.qiCost || *defender.sharedCurrentQi < defense.qiCost ||
        attacker.physicalStamina < attack.staminaCost || defender.physicalStamina < defense.staminaCost ||
        (attack.divineSenseCost > 0.0 && (!attacker.sharedDivineSense ||
            *attacker.sharedDivineSense + 1.0e-9 < attack.divineSenseCost)) ||
        (defense.divineSenseCost > 0.0 && (!defender.sharedDivineSense ||
            *defender.sharedDivineSense + 1.0e-9 < defense.divineSenseCost)))
        return {"Attack-versus-defense unavailable: a skill type or resource requirement is not met.", 0, 0, false, false};
    if (!defender.anatomyHealth.empty() &&
        (!defender.anatomyHealth.contains(attacker.targetAnatomy) ||
         (defender.anatomySoulNodes.contains(attacker.targetAnatomy) &&
          defender.anatomySoulNodes.at(attacker.targetAnatomy))))
        return {"Invalid target: " + attacker.targetAnatomy + " is not a physical anatomy node of " +
            defender.name + ".", 0, 0, false, false};

    *attacker.sharedCurrentQi -= attack.qiCost;
    attacker.physicalStamina -= attack.staminaCost;
    *defender.sharedCurrentQi -= defense.qiCost;
    defender.physicalStamina -= defense.staminaCost;
    if (attack.divineSenseCost > 0.0 && attacker.sharedDivineSense)
        *attacker.sharedDivineSense =
            std::max(0.0, *attacker.sharedDivineSense - attack.divineSenseCost);
    if (defense.divineSenseCost > 0.0 && defender.sharedDivineSense)
        *defender.sharedDivineSense =
            std::max(0.0, *defender.sharedDivineSense - defense.divineSenseCost);
    const double scale = std::clamp(damageScale, 0.0, 1.0) *
        (1.0 + std::clamp(attacker.momentum, 0.0, balance_.combat.momentumCap) *
            balance_.combat.momentumPerPoint +
            std::min(attacker.momentumFlipStreak,
                std::max(0, balance_.combat.momentumFlipMaxStreak)) *
                balance_.combat.momentumFlipBonusPerStreak);
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const double elementMultiplier = elementalDamageMultiplier(defender, attack.elementId);
    const double physical = std::max(0.0,
        attack.physicalDamage - totalBodyDefense(defender) -
        defense.physicalDefense) * scale * elementMultiplier;
    const double soul = std::max(0.0,
        attack.soulDamage - totalSoulDefense(defender) - defense.soulDefense) * scale *
        elementMultiplier;
    const auto damage = applyDamage(defender, physical, soul, actualTarget);
    if (damage.physicalApplied > 0.0 || damage.soulApplied > 0.0) onAttackLanded(attacker, defender);
    else onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
    std::string message = defender.alive ? defense.name + " absorbs the attack."
                                         : defender.name + " is defeated.";
    if (redirected)
        message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
            " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
    appendTargetFallback(message, damage, actualTarget);
    std::ostringstream detail;
    detail << "VERBOSE attack-vs-defense: " << attack.name << " base "
        << attack.physicalDamage << " phys / " << attack.soulDamage << " soul | +Str "
        << meanCombatantOutput(attacker, true) << " | action scale x" << scale
        << " | defense " << defense.name << " " << defense.physicalDefense << " phys / "
        << defense.soulDefense << " soul | -Def " << totalBodyDefense(defender) << " / "
        << totalSoulDefense(defender) << " | element x" << elementMultiplier
        << " | target " << actualTarget << " dmg x" << damage.targetMultiplier
        << " | pre-armor " << damage.physicalBeforeArmor << " / "
        << damage.soulBeforeArmor
        << " | armor " << defender.armorPhysicalReductionPercent * 100.0 << "% cap "
        << defender.armorPhysicalAbsorptionCap << " absorbed " << damage.physicalAbsorbed
        << " / " << damage.soulAbsorbed
        << " | applied " << damage.physicalApplied << " / " << damage.soulApplied
        << " | durability -" << damage.armorDurabilityLost
        << (damage.armorSlots.empty() ? "" : " (" + damage.armorSlots + ")");
    core::CombatResult result;
    result.message = message;
    result.physicalDamage = damage.physicalApplied;
    result.soulDamage = damage.soulApplied;
    result.combatEnded = !defender.alive;
    result.playerEscaped = false;
    result.succeeded = damage.physicalApplied > 0.0 || damage.soulApplied > 0.0;
    result.attackConnected = true;
    result.defenseApplied = true;
    result.detail = detail.str();
    result.anatomyNode = actualTarget;
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = defender.anatomyCritical.contains(actualTarget) &&
        defender.anatomyCritical.at(actualTarget);
    result.missed = !result.succeeded && defender.alive;
    result.blocked = !result.succeeded && defender.alive;
    result.redirected = redirected;
    result.physicalBeforeArmor = damage.physicalBeforeArmor;
    result.soulBeforeArmor = damage.soulBeforeArmor;
    result.physicalAbsorbed = damage.physicalAbsorbed;
    result.soulAbsorbed = damage.soulAbsorbed;
    return result;
}

terra::core::CombatResult CombatEngine::useDefensiveSkill(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, const terra::core::CombatSkill& skill,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    if (!skill.defensive || !defender.sharedCurrentQi || *defender.sharedCurrentQi < skill.qiCost ||
        defender.physicalStamina < skill.staminaCost)
        return {"Defense unavailable: wrong type or insufficient resources.", 0, 0, false, false};
    *defender.sharedCurrentQi -= skill.qiCost;
    defender.physicalStamina -= skill.staminaCost;
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const double physical = std::max(0.0,
        incomingPhysical(attacker, incomingPhysicalDamage) - totalBodyDefense(defender) -
        skill.physicalDefense);
    const double soul = std::max(0.0, incomingSoulDamage - totalSoulDefense(defender) -
        skill.soulDefense);
    const auto damage = applyDamage(defender, physical, soul, actualTarget);
    if (damage.physicalApplied > 0.0 || damage.soulApplied > 0.0) onAttackLanded(attacker, defender);
    else onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
    std::string message = defender.alive ? skill.name + " mitigates the incoming attack."
                                         : defender.name + " is defeated.";
    if (redirected)
        message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
            " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
    appendTargetFallback(message, damage, actualTarget);
    return {message, damage.physicalApplied, damage.soulApplied, !defender.alive, false,
            damage.physicalApplied <= 0.0 && damage.soulApplied <= 0.0, false, true};
}

terra::core::CombatResult CombatEngine::useQuickDefense(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, const terra::core::CombatSkill& skill,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    if (!skill.defensive) return {"Quick Defense requires a learned defensive skill.", 0, 0, false, false};
    if (!skill.anatomyUsable)
        return {skill.anatomyBlockReason.empty() ? "Required anatomy is too injured."
                                                 : skill.anatomyBlockReason, 0, 0, false, false};
    if (!defender.sharedCurrentQi || *defender.sharedCurrentQi < skill.qiCost ||
        defender.physicalStamina < skill.staminaCost)
        return {"Quick Defense failed: insufficient Qi or stamina.", 0, 0, false, false};
    *defender.sharedCurrentQi -= skill.qiCost;
    defender.physicalStamina -= skill.staminaCost;
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const double dexRatio = meanCombatantOutput(defender, false) /
        std::max(0.01, meanCombatantOutput(attacker, false));
    if (dexRatio < skill.quickDefenseAttributeRequirement) {
        auto failed = performBasicDefense(defender, incomingPhysical(attacker, incomingPhysicalDamage),
            incomingSoulDamage, actualTarget);
        if (failed.physicalDamage > 0.0 || failed.soulDamage > 0.0) onAttackLanded(attacker, defender);
        else onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
        failed.succeeded = false;
        failed.attackConnected = true;
        failed.defenseApplied = false;
        failed.message = "Quick Defense failed its Dexterity check; " + failed.message;
        if (redirected)
            failed.message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
                " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
        return failed;
    }
    const double physical = std::max(0.0,
        incomingPhysical(attacker, incomingPhysicalDamage) - totalBodyDefense(defender) -
        skill.physicalDefense * balance_.combat.quickDefenseEffectiveness);
    const double soul = std::max(0.0,
        incomingSoulDamage - totalSoulDefense(defender) -
        skill.soulDefense * balance_.combat.quickDefenseEffectiveness);
    const auto damage = applyDamage(defender, physical, soul, actualTarget);
    onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
    std::string message = defender.alive
        ? "Quick Defense succeeded using " + skill.name + " at half strength."
        : defender.name + " is defeated.";
    if (redirected)
        message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
            " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
    appendTargetFallback(message, damage, actualTarget);
    return {message, damage.physicalApplied, damage.soulApplied, !defender.alive, false, true,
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
        double incomingPhysicalDamage, double incomingSoulDamage,
        const std::string& anatomyNode) {
    const double physical = std::max(0.0, incomingPhysicalDamage - totalBodyDefense(defender));
    const double soul = std::max(0.0, incomingSoulDamage - totalSoulDefense(defender));
    const auto damage = applyDamage(defender, physical, soul, anatomyNode);
    std::string message = defender.alive
        ? "Basic defense takes the full attack against natural defenses."
        : defender.name + " is defeated.";
    appendTargetFallback(message, damage, anatomyNode);
    return {message, damage.physicalApplied, damage.soulApplied, !defender.alive, false, false,
            true, false};
}

terra::core::CombatResult CombatEngine::resolveReaction(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, terra::core::CombatAction reaction, double physical, double soul) {
    const double rawPhysical = incomingPhysical(attacker, physical);
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const auto annotate = [&](terra::core::CombatResult result) {
        if (redirected)
            result.message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
                " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
        return result;
    };
    const auto settleBasic = [&](terra::core::CombatResult result) {
        if (result.physicalDamage > 0.0 || result.soulDamage > 0.0)
            onAttackLanded(attacker, defender);
        else
            onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
        result.succeeded = result.physicalDamage <= 0.0 && result.soulDamage <= 0.0;
        return annotate(result);
    };

    if (reaction == terra::core::CombatAction::Endure || reaction == terra::core::CombatAction::Defend)
        return settleBasic(performBasicDefense(defender, rawPhysical, soul, actualTarget));

    const double chance = evadeChance(defender, attacker);
    if (reaction == terra::core::CombatAction::Evade) {
        if (check(rngRef(), chance)) {
            const double takenPhysical = std::max(0.0, rawPhysical - totalBodyDefense(defender)) *
                balance_.combat.evadeDamageFraction;
            const double takenSoul = std::max(0.0, soul - totalSoulDefense(defender)) *
                balance_.combat.evadeDamageFraction;
            const auto damage = applyDamage(defender, takenPhysical, takenSoul, actualTarget);
            onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
            const int avoided = static_cast<int>(std::round((1.0 - balance_.combat.evadeDamageFraction) * 100.0));
            std::string message = "Evade succeeded; " + std::to_string(avoided) +
                "% of the post-defense damage was avoided.";
            appendTargetFallback(message, damage, actualTarget);
            return annotate({message, damage.physicalApplied, damage.soulApplied,
                !defender.alive, false, true});
        }
        auto failed = performBasicDefense(defender, rawPhysical, soul, actualTarget);
        onAttackLanded(attacker, defender);
        failed.succeeded = false;
        failed.message = "Evade failed: the incoming attack was not avoided. " + failed.message;
        return annotate(failed);
    }
    if (reaction == terra::core::CombatAction::Parry) {
        const double strengthRatio = meanCombatantOutput(defender, true) /
        std::max(0.01, meanCombatantOutput(attacker, true));
        if (chance <= 0.0 || strengthRatio < balance_.combat.parryMinimumStrengthRatio ||
            meanCombatantOutput(defender, false) /
                    std::max(0.01, meanCombatantOutput(attacker, false)) <
                balance_.combat.parryMinimumDexRatio ||
            !check(rngRef(), chance)) {
            auto failed = performBasicDefense(defender, rawPhysical, soul, actualTarget);
            onAttackLanded(attacker, defender);
            failed.succeeded = false;
            failed.message = "Parry failed: the Dexterity/Strength requirement or success roll was not met. " + failed.message;
            return annotate(failed);
        }
        const double takenPhysical = std::max(0.0, rawPhysical - totalBodyDefense(defender)) *
            balance_.combat.parryDamageFraction;
        const double takenSoul = std::max(0.0, soul - totalSoulDefense(defender)) *
            balance_.combat.parryDamageFraction;
        const auto damage = applyDamage(defender, takenPhysical, takenSoul, actualTarget);
        onDefenseSucceeded(defender, balance_.combat.parryMomentumGain);
        std::string message = defender.alive
            ? "Parry succeeded; momentum surged for the next exchange."
            : defender.name + " is defeated.";
        appendTargetFallback(message, damage, actualTarget);
        return annotate({message, damage.physicalApplied, damage.soulApplied,
                !defender.alive, false, true, true, false});
    }
    if (reaction == terra::core::CombatAction::QuickDefense)
        return {"Choose a learned defensive technique for Quick Defense.", 0, 0, false, false, false};
    return settleBasic(performBasicDefense(defender, rawPhysical, soul, actualTarget));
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
    const double strengthRatio = meanCombatantOutput(slower, true) /
        std::max(0.01, meanCombatantOutput(faster, true));
    if (strengthRatio < balance_.combat.staggerStrengthRatio) return 0.0;
    const double span = std::max(0.001, 2.0 - balance_.combat.staggerStrengthRatio);
    return std::clamp(balance_.combat.staggerMinimumScale +
        (strengthRatio - balance_.combat.staggerStrengthRatio) *
        (balance_.combat.staggerMaximumScale - balance_.combat.staggerMinimumScale) / span,
        balance_.combat.staggerMinimumScale, balance_.combat.staggerMaximumScale);
}

} // namespace terra::systems
