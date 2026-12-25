#include "CombatEngine.h"

#include "systems/CharacterModifiers.h"

#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <optional>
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

std::string number(double value, int precision = 2) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(precision);
    out << value;
    return out.str();
}

std::string percentText(double fraction, int precision = 1) {
    return number(fraction * 100.0, precision) + "%";
}

std::string anatomyDisplayName(const core::Combatant& target, const std::string& nodeId) {
    const auto found = target.anatomyNames.find(nodeId);
    return found == target.anatomyNames.end() ? nodeId : found->second;
}

double poiseBonus(const config::BalanceConfig& balance, const core::Combatant& target) {
    return std::min(target.consecutiveDefenses,
        std::max(0, balance.combat.consecutiveDefenseMaxTurns)) *
        balance.combat.consecutiveDefenseBonusPerTurn;
}

std::string detailWithoutTitle(const std::string& detail) {
    const auto newline = detail.find('\n');
    return newline == std::string::npos ? std::string{} : detail.substr(newline + 1);
}

std::string costText(const core::CombatSkill& skill) {
    std::ostringstream out;
    bool any = false;
    const auto append = [&](const char* label, double value, int precision) {
        if (value <= 0.0) return;
        if (any) out << ", ";
        out << label << " " << number(value, precision);
        any = true;
    };
    append("Qi", skill.qiCost, 2);
    append("stamina", skill.staminaCost, 1);
    append("divine sense", skill.divineSenseCost, 2);
    return any ? out.str() : "none";
}

void appendAttackerOutputLine(std::ostringstream& out, const core::Combatant& attacker,
                              double momentumBefore) {
    out << "Attacker: strength output " << number(meanCombatantOutput(attacker, true))
        << ", dexterity output " << number(meanCombatantOutput(attacker, false))
        << ", speed " << number(attacker.speed) << " + momentum "
        << number(momentumBefore) << "\n";
}

void appendScalingLine(std::ostringstream& out, double actionScale, double momentumMultiplier,
                       double momentumBefore, int flipStreak) {
    out << "Scaling: action x" << number(actionScale) << " * momentum x"
        << number(momentumMultiplier) << " (" << number(momentumBefore)
        << " momentum, flip streak " << flipStreak << ") = x"
        << number(actionScale * momentumMultiplier) << "\n";
}

void appendElementLine(std::ostringstream& out, const core::Combatant& defender,
                       const std::string& elementId, double multiplier) {
    out << "Element: ";
    if (elementId.empty()) {
        out << "none -> x" << number(multiplier) << "\n";
        return;
    }
    out << elementId;
    const auto found = defender.elementalResistance.find(elementId);
    if (found != defender.elementalResistance.end())
        out << " (resistance " << percentText(found->second) << ")";
    out << " -> x" << number(multiplier) << "\n";
}

void appendDefenseLine(std::ostringstream& out,
                       double bodyPhysical, double armorPhysical, double poise,
                       double techniquePhysical, double totalPhysical,
                       double soulBase, double armorSoul, double specialSoul,
                       double techniqueSoul, double totalSoul) {
    out << "Defense: body " << number(bodyPhysical) << " + armor " << number(armorPhysical);
    if (poise > 0.0) out << " + poise " << number(poise);
    if (techniquePhysical > 0.0) out << " + technique " << number(techniquePhysical);
    out << " = " << number(totalPhysical) << " physical";
    out << "; soul " << number(soulBase) << " + armor " << number(armorSoul);
    if (specialSoul > 0.0) out << " + special " << number(specialSoul);
    if (poise > 0.0) out << " + poise " << number(poise);
    if (techniqueSoul > 0.0) out << " + technique " << number(techniqueSoul);
    out << " = " << number(totalSoul) << " soul\n";
}

void appendTargetLine(std::ostringstream& out, const core::Combatant& defender,
                      const std::string& requested, const std::string& actual,
                      bool redirected, double multiplier, bool critical) {
    out << "Target: ";
    if (requested.empty() || requested == actual) {
        out << anatomyDisplayName(defender, actual);
    } else {
        out << anatomyDisplayName(defender, requested) << " -> "
            << anatomyDisplayName(defender, actual);
    }
    out << " (damage x" << number(multiplier) << ")";
    if (critical) out << " [critical]";
    if (redirected) out << " [redirected]";
    out << "\n";
}

void appendArmorLines(std::ostringstream& out, const core::Combatant& defender,
                      const DamageApplication& damage) {
    out << "Armor: physical " << percentText(defender.armorPhysicalReductionPercent)
        << " (cap " << number(defender.armorPhysicalAbsorptionCap) << "), soul "
        << percentText(defender.armorSoulReductionPercent) << " (cap "
        << number(defender.armorSoulAbsorptionCap) << ")\n";
    out << "Absorbed: " << number(damage.physicalAbsorbed) << " physical / "
        << number(damage.soulAbsorbed) << " soul\n";
    out << "Durability: -" << damage.armorDurabilityLost;
    if (!damage.armorSlots.empty()) out << " (" << damage.armorSlots << ")";
    out << "\n";
}

void appendAppliedLine(std::ostringstream& out, const core::Combatant& defender,
                       const DamageApplication& damage) {
    out << "Applied: " << number(damage.physicalApplied) << " physical / "
        << number(damage.soulApplied) << " soul";
    const auto health = defender.anatomyHealth.find(damage.node);
    const auto maximum = defender.anatomyMaximumHealth.find(damage.node);
    if (!damage.node.empty() && health != defender.anatomyHealth.end() &&
        maximum != defender.anatomyMaximumHealth.end()) {
        out << " | " << anatomyDisplayName(defender, damage.node) << " "
            << number(health->second, 1) << "/" << number(maximum->second, 1);
    }
    out << "\n";
    if (damage.spillAmount > 0.0 && !damage.spillNode.empty())
        out << "Spillover: " << anatomyDisplayName(defender, damage.spillNode)
            << " -" << number(damage.spillAmount) << "\n";
}

void appendMomentumPoiseLine(std::ostringstream& out,
                             const core::Combatant& attacker, double attackerMomentumBefore,
                             int attackerPoiseBefore,
                             const core::Combatant& defender, double defenderMomentumBefore,
                             int defenderPoiseBefore) {
    out << "Momentum: " << attacker.name << " " << number(attackerMomentumBefore)
        << " -> " << number(attacker.momentum) << " | " << defender.name << " "
        << number(defenderMomentumBefore) << " -> " << number(defender.momentum) << "\n";
    out << "Poise: " << attacker.name << " " << attackerPoiseBefore << " -> "
        << attacker.consecutiveDefenses << " | " << defender.name << " "
        << defenderPoiseBefore << " -> " << defender.consecutiveDefenses << "\n";
}
}

double CombatEngine::bloodDelta(const terra::core::Combatant& combatant) const {
    const double live = bloodFactorForPercent(
        std::clamp(combatant.bloodPercentLive(), 0.0, 1.0), balance_);
    return std::clamp(live / std::max(1.0e-9, combatant.bloodFactorAtCreation), 0.0, 2.0);
}

void CombatEngine::applyPendingBloodStrike(terra::core::Combatant& target,
                                           DamageApplication& result) {
    PendingBloodStrike& pending = pendingBlood_;
    pending.bleedApplied = 0.0;
    pending.toxinApplied = 0.0;
    pending.toxinAppliedType.clear();
    pending.bloodCostSelf = 0.0;
    pending.bloodRestoredSelf = 0.0;
    const core::CombatSkill* skill = pending.skill;
    core::Combatant* attacker = pending.attacker;
    if (skill == nullptr) return;
    // Self blood cost/restore/drain (blood spells), floored at the death
    // threshold so a self-cost never kills outright.
    if (attacker != nullptr && attacker->anatomyHealth.contains("blood")) {
        const double maxBlood = attacker->anatomyMaximumHealth.contains("blood")
            ? attacker->anatomyMaximumHealth.at("blood") : 0.0;
        double& blood = attacker->anatomyHealth.at("blood");
        if (maxBlood > 0.0) {
            const double floorBlood = balance_.blood.deathThreshold * maxBlood;
            if (skill->bloodCostPercent > 0.0) {
                const double before = blood;
                blood = std::max(floorBlood, blood - skill->bloodCostPercent / 100.0 * maxBlood);
                pending.bloodCostSelf = before - blood;
            }
            double restore = skill->bloodRestorePercent / 100.0 * maxBlood;
            if (skill->bloodDrainPercent > 0.0)
                restore += skill->bloodDrainPercent / 100.0 * result.physicalApplied;
            if (restore > 0.0) {
                const double before = blood;
                blood = std::min(maxBlood, blood + restore);
                pending.bloodRestoredSelf = blood - before;
            }
        }
    }
    if (result.physicalApplied <= 0.0 || result.node.empty()) return;
    if (result.armorCoveredBeforeHit) return;
    if (result.preHitCondition >= balance_.blood.bleedProcConditionBelow) return;
    if (skill->bleedChance > 0.0 && skill->bleedAmount > 0.0 &&
        check(rngRef(), std::clamp(skill->bleedChance, 0.0, 1.0))) {
        target.bloodLossByPart[result.node] += skill->bleedAmount;
        pending.bleedApplied = skill->bleedAmount;
        result.bleedApplied = skill->bleedAmount;
    }
    if (!skill->toxinType.empty() && skill->toxinChance > 0.0 && skill->toxinAmount > 0.0 &&
        check(rngRef(), std::clamp(skill->toxinChance, 0.0, 1.0))) {
        target.toxinsByPart[result.node][skill->toxinType] += skill->toxinAmount;
        pending.toxinApplied = skill->toxinAmount;
        pending.toxinAppliedType = skill->toxinType;
        result.toxinApplied = skill->toxinAmount;
        result.toxinAppliedType = skill->toxinType;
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
    if (!isAimableAnatomyTarget(target, node)) {
        node = deterministicAnatomyTarget(target);
        result.fallback = true;
    }
    result.node = node;
    // Blood strike context (v56): pre-hit condition + pre-hit armor coverage
    // decide bleed/toxin procs; the hit that breaks the last covering layer
    // is still blocked because coverage is captured before durability loss.
    {
        const auto health = target.anatomyHealth.find(node);
        const auto maximum = target.anatomyMaximumHealth.find(node);
        const double maxHealth = maximum == target.anatomyMaximumHealth.end()
            ? 100.0 : std::max(0.001, maximum->second);
        result.preHitCondition = health == target.anatomyHealth.end()
            ? 1.0 : std::clamp(health->second / maxHealth, 0.0, 1.0);
        bool covered = false;
        if (!target.armorLayers.empty()) {
            for (const auto& layer : target.armorLayers) {
                if (layer.durability <= 0) continue;
                if (armorCoverageWeight(target, layer, node) > 0.0) { covered = true; break; }
            }
        } else {
            covered = target.armorDurability > 0;
        }
        result.armorCoveredBeforeHit = covered;
    }
    const double targetMultiplier = target.anatomyTargetDamageMultiplier.contains(node)
        ? std::max(0.0, target.anatomyTargetDamageMultiplier.at(node)) : 1.0;
    const double prePhysical = std::max(0.0, physical) * targetMultiplier;
    const double preSoul = std::max(0.0, soul) * targetMultiplier;
    result.targetMultiplier = targetMultiplier;
    result.physicalBeforeArmor = prePhysical;
    result.soulBeforeArmor = preSoul;
    double appliedPhysical = prePhysical;
    double appliedSoul = preSoul;
    NodeArmorStats armorStats = combatantArmorForNode(target, node);
    const auto assignAggregateArmor = [&target](const NodeArmorStats& stats) {
        target.armorPhysicalReductionPercent = stats.physicalReductionPercent;
        target.armorPhysicalAbsorptionCap = stats.physicalAbsorptionCap;
        target.armorSoulReductionPercent = stats.soulReductionPercent;
        target.armorSoulAbsorptionCap = stats.soulAbsorptionCap;
        target.armorFlatPhysicalDefense = stats.physicalFlatDefense;
        target.armorFlatSoulDefense = stats.soulFlatDefense;
        target.armorDurability = stats.durability;
        target.armorMaximumDurability = stats.maximumDurability;
    };
    assignAggregateArmor(armorStats);
    if (armorStats.durability > 0) {
        const auto mitigate = [](double damage, double percent, double cap) {
            if (damage <= 0.0 || percent <= 0.0 || cap <= 0.0) return damage;
            const double reduction = std::min(damage * std::clamp(percent, 0.0, 1.0), cap);
            return std::max(0.0, damage - reduction);
        };
        appliedPhysical = mitigate(prePhysical, armorStats.physicalReductionPercent,
            armorStats.physicalAbsorptionCap);
        appliedSoul = mitigate(preSoul, armorStats.soulReductionPercent,
            armorStats.soulAbsorptionCap);
    }

    int armorDurabilityLost = 0;
    std::string armorSlots;
    const auto damageArmorLayer = [&target, &node, &armorDurabilityLost, &armorSlots,
                                   &prePhysical, &preSoul](
            double damage, bool soulDamage) {
        if (!target.armorLayers.empty()) {
            terra::core::CombatArmorLayer* best = nullptr;
            double bestCap = 0.0;
            for (auto& layer : target.armorLayers) {
                if (layer.durability <= 0) continue;
                const double coverage = armorCoverageWeight(target, layer, node);
                if (coverage <= 0.0) continue;
                const double cap = (soulDamage ? layer.soulAbsorptionCap
                                               : layer.physicalAbsorptionCap) * coverage;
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
            return;
        }
        // Legacy/synthetic combatants with aggregate armor only.
        if (target.armorDurability <= 0 || damage <= 0.0) return;
        if (prePhysical >= target.armorPhysicalAbsorptionCap * 2.0 ||
            preSoul >= target.armorSoulAbsorptionCap * 2.0) {
            armorDurabilityLost = target.armorDurability;
            target.armorDurability = 0;
            target.pendingArmorDurabilityLoss = std::max(target.pendingArmorDurabilityLoss,
                target.armorMaximumDurability);
        } else {
            armorDurabilityLost = 1;
            ++target.pendingArmorDurabilityLoss;
        }
    };
    if (!target.armorLayers.empty()) {
        damageArmorLayer(prePhysical, false);
        damageArmorLayer(preSoul, true);
    } else if (target.armorDurability > 0) {
        damageArmorLayer(prePhysical, false);
    }
    // Refresh live aggregates for the resolved node after durability loss.
    armorStats = combatantArmorForNode(target, node);
    if (target.armorLayers.empty() && target.armorDurability <= 0) {
        armorStats = {};
    }
    assignAggregateArmor(armorStats);
    result.physicalAbsorbed = std::max(0.0, prePhysical - appliedPhysical);
    result.soulAbsorbed = std::max(0.0, preSoul - appliedSoul);
    result.armorDurabilityLost = armorDurabilityLost;
    result.armorSlots = armorSlots;
    target.soulHp = std::clamp(target.soulHp - appliedSoul, 0.0, target.maximumSoulHp);
    result.physicalApplied = std::max(0.0, appliedPhysical);
    result.soulApplied = std::max(0.0, appliedSoul);
    if (!node.empty() && target.anatomyHealth.contains(node))
        target.anatomyHealth[node] = std::max(0.0, target.anatomyHealth[node] - result.physicalApplied);
    applyPendingBloodStrike(target, result);

    // Generic region spillover: region hits can wound protected children.
    // Torso -> heart/lungs, Head -> eyes/ears. Chance/fraction use the region's
    // post-hit condition; fractions are configured per region.
    if (!node.empty() && result.physicalApplied > 0.0 && isRegionNode(target, node)) {
        const bool headRegion = node == "head";
        std::vector<std::string> candidates;
        for (const auto& [childId, parent] : target.anatomyProtectedBy) {
            if (parent == node) candidates.push_back(childId);
        }
        if (candidates.empty()) {
            // Legacy/synthetic combatants without parent metadata.
            if (node == "torso") candidates = {"heart", "lungs"};
            else if (node == "head") candidates = {"eyes", "ears"};
            std::sort(candidates.begin(), candidates.end());
        }
        std::vector<std::string> viable;
        for (const auto& childId : candidates) {
            const auto health = target.anatomyHealth.find(childId);
            if (health != target.anatomyHealth.end() && health->second > 0.0 &&
                !isNodeDisabled(target, childId))
                viable.push_back(childId);
        }
        if (!viable.empty()) {
            const double parentFrac = nodeCondition(target, node);
            const double threshold = std::clamp(headRegion
                ? balance_.combat.headSpilloverThreshold : balance_.combat.torsoSpilloverThreshold,
                0.0, 1.0);
            const double chanceScale = std::max(0.0, headRegion
                ? balance_.combat.headSpilloverChanceScale : balance_.combat.torsoSpilloverChanceScale);
            const double minFraction = std::max(0.0, headRegion
                ? balance_.combat.headSpilloverMinFraction : balance_.combat.torsoSpilloverMinFraction);
            const double maxFraction = std::max(minFraction, headRegion
                ? balance_.combat.headSpilloverMaxFraction : balance_.combat.torsoSpilloverMaxFraction);
            const bool guaranteed = parentFrac < threshold;
            const double chance = guaranteed ? 1.0
                : std::clamp((1.0 - parentFrac) * chanceScale, 0.0, 1.0);
            if (check(rngRef(), chance)) {
                std::uniform_int_distribution<std::size_t> pick(0, viable.size() - 1);
                const std::string& targetChild = viable[pick(rngRef())];
                double fraction = minFraction;
                if (guaranteed && threshold > 0.0) {
                    fraction = minFraction + (maxFraction - minFraction) *
                        std::clamp((threshold - parentFrac) / threshold, 0.0, 1.0);
                }
                result.spillAmount = result.physicalApplied * std::max(0.0, fraction);
                result.spillNode = targetChild;
                target.anatomyHealth[targetChild] =
                    std::max(0.0, target.anatomyHealth[targetChild] - result.spillAmount);
            }
        }
    }

    for (auto& [id, health] : target.anatomyHealth) {
        if (target.anatomyBloodNodes.contains(id) && target.anatomyBloodNodes.at(id)) continue;
        if (health > 0.0) continue;
        if (target.anatomySoulNodes.contains(id) && target.anatomySoulNodes.at(id)) continue;
        if (isRegionNode(target, id)) continue;
        const bool dismemberable = target.anatomyDismemberable.contains(id) &&
            target.anatomyDismemberable.at(id);
        if (dismemberable) {
            target.anatomyDismembered[id] = true;
        } else {
            target.anatomyDestroyed[id] = true;
        }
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
    std::string protectionParent;
    if (const auto parent = defender.anatomyProtectedBy.find(nodeId);
        parent != defender.anatomyProtectedBy.end())
        protectionParent = parent->second;
    if (protectionParent.empty() && defender.anatomyProtectedByTorso.contains(nodeId) &&
        defender.anatomyProtectedByTorso.at(nodeId))
        protectionParent = "torso";
    const bool protectedOrgan = !protectionParent.empty();
    if (base >= 1.0 && !protectedOrgan) return 1.0;
    double chance = base;
    if (protectedOrgan) {
        const double parentCondition = nodeCondition(defender, protectionParent);
        chance = balance_.combat.internalBaseHitChance +
            (1.0 - parentCondition) * balance_.combat.internalExposureChanceScale;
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
    if (defender.anatomyHealth.at(requested) <= 0.0 && !isRegionNode(defender, requested)) {
        // Destroyed/dismembered target: redirect to an accessible healthy part.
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

double CombatEngine::totalBodyDefense(const terra::core::Combatant& target,
                                      const std::string& nodeId) const {
    const double poise = std::min(target.consecutiveDefenses,
        std::max(0, balance_.combat.consecutiveDefenseMaxTurns)) *
        balance_.combat.consecutiveDefenseBonusPerTurn;
    const NodeArmorStats armor = combatantArmorForNode(target, nodeId);
    return combatantNodePhysicalDefense(target, nodeId) +
        armor.physicalFlatDefense + poise;
}

double CombatEngine::totalSoulDefense(const terra::core::Combatant& target,
                                      const std::string& nodeId) const {
    const double poise = std::min(target.consecutiveDefenses,
        std::max(0, balance_.combat.consecutiveDefenseMaxTurns)) *
        balance_.combat.consecutiveDefenseBonusPerTurn;
    const NodeArmorStats armor = combatantArmorForNode(target, nodeId);
    return combatantNodeSoulDefense(target, nodeId) +
        armor.soulFlatDefense + target.specialSoulDefenseBonus + poise;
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

bool CombatEngine::isNodeDisabled(const terra::core::Combatant& target,
                                  const std::string& nodeId) const {
    if (target.anatomyDismembered.contains(nodeId) && target.anatomyDismembered.at(nodeId))
        return true;
    if (target.anatomyDestroyed.contains(nodeId) && target.anatomyDestroyed.at(nodeId))
        return true;
    return false;
}

bool CombatEngine::isRegionNode(const terra::core::Combatant& target,
                                const std::string& nodeId) const {
    if (target.anatomyRegion.contains(nodeId) && target.anatomyRegion.at(nodeId)) return true;
    for (const auto& [childId, parent] : target.anatomyProtectedBy) {
        (void)childId;
        if (parent == nodeId) return true;
    }
    return nodeId == "torso" || nodeId == "head";
}

bool CombatEngine::validAnatomyTarget(const terra::core::Combatant& target,
                                      const std::string& nodeId) const {
    // Legacy/synthetic combatants without anatomy are initialized to the
    // standard fallback map by applyDamage; "torso" exists in that map.
    if (target.anatomyHealth.empty()) return nodeId == "torso" || nodeId == "head" ||
        nodeId == "arm" || nodeId == "leg";
    if (!target.anatomyHealth.contains(nodeId)) return false;
    if (target.anatomyTargetable.contains(nodeId) &&
        !target.anatomyTargetable.at(nodeId)) return false;
    if (target.anatomySoulNodes.contains(nodeId) && target.anatomySoulNodes.at(nodeId)) return false;
    if (isNodeDisabled(target, nodeId)) return false;
    // Directly hittable targets must have health remaining. Regions remain
    // aimable at zero through isAimableAnatomyTarget instead.
    if (target.anatomyHealth.at(nodeId) <= 0.0) return false;
    return true;
}

bool CombatEngine::isAimableAnatomyTarget(const terra::core::Combatant& target,
                                          const std::string& nodeId) const {
    if (target.anatomyHealth.empty())
        return nodeId == "torso" || nodeId == "head" || nodeId == "arm" || nodeId == "leg";
    if (!target.anatomyHealth.contains(nodeId)) return false;
    if (target.anatomyTargetable.contains(nodeId) &&
        !target.anatomyTargetable.at(nodeId)) return false;
    if (target.anatomySoulNodes.contains(nodeId) && target.anatomySoulNodes.at(nodeId)) return false;
    if (isRegionNode(target, nodeId)) return true;
    return validAnatomyTarget(target, nodeId);
}

std::string CombatEngine::deterministicAnatomyTarget(const terra::core::Combatant& target) const {
    if (validAnatomyTarget(target, "torso")) return "torso";
    if (validAnatomyTarget(target, "head")) return "head";
    // Generic fallback must not silently choose a protected child (heart,
    // lungs, eyes, ears) while an accessible target exists.
    const auto isProtected = [&target](const std::string& id) {
        const auto found = target.anatomyProtectedBy.find(id);
        return found != target.anatomyProtectedBy.end() && !found->second.empty();
    };
    std::vector<std::string> accessible;
    std::vector<std::string> anyViable;
    for (const auto& [id, health] : target.anatomyHealth) {
        (void)health;
        if (!validAnatomyTarget(target, id)) continue;
        anyViable.push_back(id);
        if (!isProtected(id)) accessible.push_back(id);
    }
    std::sort(accessible.begin(), accessible.end());
    if (!accessible.empty()) return accessible.front();
    std::sort(anyViable.begin(), anyViable.end());
    return anyViable.empty() ? std::string{} : anyViable.front();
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
    // Landing an attack spends the attacker's momentum back to zero.
    attacker.momentum = 0.0;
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

void CombatEngine::onAttackFailed(terra::core::Combatant& attacker,
                                  terra::core::Combatant& defender) {
    const double gain = balance_.combat.momentumAttackerGain;
    attacker.momentum += gain;
    if (gain != 0.0) {
        if (attacker.lastMomentumDelta != 0.0 &&
            (gain > 0.0) != (attacker.lastMomentumDelta > 0.0))
            attacker.momentumFlipStreak = std::min(
                std::max(0, balance_.combat.momentumFlipMaxStreak),
                attacker.momentumFlipStreak + 1);
        attacker.lastMomentumDelta = gain;
    }
    // The defender held the line and builds poise, but no momentum.
    defender.consecutiveDefenses += 1;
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
        const std::string& elementId, const terra::core::CombatSkill* skill) {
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
    const double attackerMomentumBefore = attacker.momentum;
    const int attackerFlipBefore = attacker.momentumFlipStreak;
    const int attackerPoiseBefore = attacker.consecutiveDefenses;
    const double defenderMomentumBefore = defender.momentum;
    const int defenderPoiseBefore = defender.consecutiveDefenses;
    const double momentumBonus = std::clamp(attacker.momentum, 0.0, balance_.combat.momentumCap) *
            balance_.combat.momentumPerPoint +
        std::min(attacker.momentumFlipStreak,
            std::max(0, balance_.combat.momentumFlipMaxStreak)) *
            balance_.combat.momentumFlipBonusPerStreak;
    const double actionScale = std::clamp(damageScale, 0.0, 1.0);
    const double momentumMultiplier = 1.0 + momentumBonus;
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const NodeArmorStats armor = combatantArmorForNode(defender, actualTarget);
    const double defensePhysical = totalBodyDefense(defender, actualTarget);
    const double defenseSoul = totalSoulDefense(defender, actualTarget);
    const double defenderPoise = poiseBonus(balance_, defender);
    const double armorPhysicalFlat = armor.physicalFlatDefense;
    const double armorSoulFlat = armor.soulFlatDefense;
    const double specialSoul = defender.specialSoulDefenseBonus;
    const double elementMultiplier = elementalDamageMultiplier(defender, elementId);
    // Live blood delta (v56): mid-bout blood loss weakens attacks/defenses
    // relative to the factor baked in at combatant creation (exactly once).
    const double attackerDelta = bloodDelta(attacker);
    const double defenderDelta = bloodDelta(defender);
    const double physical = std::max(0.0, basePhysicalDamage * attackerDelta -
        defensePhysical * defenderDelta) *
        actionScale * momentumMultiplier * elementMultiplier;
    const double soul = std::max(0.0, baseSoulDamage * attackerDelta -
        defenseSoul * defenderDelta) *
        actionScale * momentumMultiplier * elementMultiplier;
    pendingBlood_.skill = skill;
    pendingBlood_.attacker = &attacker;
    const auto damage = applyDamage(defender, physical, soul, actualTarget);
    pendingBlood_.skill = nullptr;
    pendingBlood_.attacker = nullptr;
    const PendingBloodStrike bloodOutcome = pendingBlood_;
    if (damage.physicalApplied > 0.0 || damage.soulApplied > 0.0) onAttackLanded(attacker, defender);
    else onAttackFailed(attacker, defender);
    std::string message = defender.alive ? "Attack resolved." : defender.name + " is defeated.";
    if (redirected)
        message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
            " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
    appendTargetFallback(message, damage, actualTarget);
    const bool critical = defender.anatomyCritical.contains(actualTarget) &&
        defender.anatomyCritical.at(actualTarget);
    std::ostringstream detail;
    detail << "Attack: " << attacker.name << " -> " << defender.name << "\n";
    detail << "Skill: base " << number(basePhysicalDamage) << " physical / "
        << number(baseSoulDamage) << " soul\n";
    appendAttackerOutputLine(detail, attacker, attackerMomentumBefore);
    appendScalingLine(detail, actionScale, momentumMultiplier, attackerMomentumBefore,
        attackerFlipBefore);
    appendElementLine(detail, defender, elementId, elementMultiplier);
    appendDefenseLine(detail, combatantNodePhysicalDefense(defender, actualTarget),
        armorPhysicalFlat, defenderPoise, 0.0,
        defensePhysical, combatantNodeSoulDefense(defender, actualTarget), armorSoulFlat,
        specialSoul, 0.0, defenseSoul);
    appendTargetLine(detail, defender, attacker.targetAnatomy, actualTarget, redirected,
        damage.targetMultiplier, critical);
    detail << "Pre-armor: " << number(damage.physicalBeforeArmor) << " physical / "
        << number(damage.soulBeforeArmor) << " soul\n";
    appendArmorLines(detail, defender, damage);
    appendAppliedLine(detail, defender, damage);
    appendMomentumPoiseLine(detail, attacker, attackerMomentumBefore, attackerPoiseBefore,
        defender, defenderMomentumBefore, defenderPoiseBefore);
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
    result.spillNode = damage.spillNode;
    result.spillAmount = damage.spillAmount;
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = critical;
    result.armorCoveredBeforeHit = damage.armorCoveredBeforeHit;
    result.bleedApplied = damage.bleedApplied;
    result.toxinAppliedType = damage.toxinAppliedType;
    result.toxinApplied = damage.toxinApplied;
    result.bloodCostSelf = bloodOutcome.bloodCostSelf;
    result.bloodRestoredSelf = bloodOutcome.bloodRestoredSelf;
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
    const double runnerSpeed = (runner.speed + runner.momentum) * legsCondition(runner);
    const double pursuerSpeed = (pursuer.speed + pursuer.momentum) * legsCondition(pursuer);
    const double catchChance = fleeCatchChance(runner, pursuer);
    const auto speedLine = [&]() {
        std::ostringstream out;
        out << "Speeds: " << runner.name << " " << number(runnerSpeed) << " (speed "
            << number(runner.speed) << " + momentum " << number(runner.momentum)
            << ", legs " << percentText(legsCondition(runner)) << ") | " << pursuer.name
            << " " << number(pursuerSpeed) << " (speed " << number(pursuer.speed)
            << " + momentum " << number(pursuer.momentum) << ", legs "
            << percentText(legsCondition(pursuer)) << ")\n";
        return out.str();
    };
    if (!canCatchFleeing(runner, pursuer)) {
        core::CombatResult result;
        result.message = runner.name + " is too fast to catch and escapes.";
        result.combatEnded = true;
        result.playerEscaped = true;
        std::ostringstream detail;
        detail << "Flee Catch: " << pursuer.name << " -> " << runner.name << "\n";
        detail << speedLine();
        detail << "Catch: chance " << percentText(catchChance)
            << " -> not possible (runner is too fast)\n";
        result.detail = detail.str();
        return result;
    }
    if (!check(rngRef(), catchChance)) {
        core::CombatResult result;
        result.message = runner.name + " slips away and escapes.";
        result.combatEnded = true;
        result.playerEscaped = true;
        std::ostringstream detail;
        detail << "Flee Catch: " << pursuer.name << " -> " << runner.name << "\n";
        detail << speedLine();
        detail << "Catch: chance " << percentText(catchChance) << " -> FAILED\n";
        result.detail = detail.str();
        return result;
    }

    const double pursuerStrength = meanCombatantOutput(pursuer, true);
    const double criticalMultiplier = balance_.combat.fleeCaughtCriticalMultiplier;
    const std::string fleeNode = isAimableAnatomyTarget(runner, "torso")
        ? std::string{"torso"} : deterministicAnatomyTarget(runner);
    const NodeArmorStats fleeArmor = combatantArmorForNode(runner, fleeNode);
    const double defensePhysical = totalBodyDefense(runner, fleeNode);
    const double defenseSoul = totalSoulDefense(runner, fleeNode);
    const double runnerPoise = poiseBonus(balance_, runner);
    const double armorPhysicalFlat = fleeArmor.physicalFlatDefense;
    const double armorSoulFlat = fleeArmor.soulFlatDefense;
    const double specialSoul = runner.specialSoulDefenseBonus;
    const double hit = std::max(0.0, pursuerStrength * criticalMultiplier - defensePhysical);
    const auto damage = applyDamage(runner, hit, 0.0, fleeNode);
    std::string message = runner.alive
        ? "Caught: guaranteed critical hit; the fight resumes with a new round."
        : runner.name + " is defeated while fleeing.";
    appendTargetFallback(message, damage, "torso");
    const bool critical = true;
    std::ostringstream detail;
    detail << "Flee Catch: " << pursuer.name << " -> " << runner.name << "\n";
    detail << speedLine();
    detail << "Catch: chance " << percentText(catchChance) << " -> SUCCEEDED\n";
    detail << "Critical hit: strength output " << number(pursuerStrength) << " * critical x"
        << number(criticalMultiplier) << " - defense " << number(defensePhysical)
        << " = " << number(hit) << " physical before target\n";
    appendDefenseLine(detail, combatantNodePhysicalDefense(runner, fleeNode),
        armorPhysicalFlat, runnerPoise, 0.0,
        defensePhysical, combatantNodeSoulDefense(runner, fleeNode), armorSoulFlat,
        specialSoul, 0.0, defenseSoul);
    appendTargetLine(detail, runner, "torso", damage.node, false, damage.targetMultiplier,
        critical);
    detail << "Pre-armor: " << number(damage.physicalBeforeArmor) << " physical / "
        << number(damage.soulBeforeArmor) << " soul\n";
    appendArmorLines(detail, runner, damage);
    appendAppliedLine(detail, runner, damage);
    core::CombatResult result;
    result.message = message;
    result.physicalDamage = damage.physicalApplied;
    result.soulDamage = damage.soulApplied;
    result.combatEnded = !runner.alive;
    result.playerEscaped = false;
    result.succeeded = true;
    result.attackConnected = damage.physicalApplied > 0.0 || damage.soulApplied > 0.0;
    result.defenseApplied = false;
    result.detail = detail.str();
    result.anatomyNode = damage.node;
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = critical;
    result.physicalBeforeArmor = damage.physicalBeforeArmor;
    result.soulBeforeArmor = damage.soulBeforeArmor;
    result.physicalAbsorbed = damage.physicalAbsorbed;
    result.soulAbsorbed = damage.soulAbsorbed;
    result.spillNode = damage.spillNode;
    result.spillAmount = damage.spillAmount;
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
        skill.soulDamage, damageScale, skill.elementId, &skill);
    attacker.activeTargetingBonuses.clear();
    return result;
}

terra::core::CombatResult CombatEngine::useOffensiveSkillWithReaction(
        terra::core::Combatant& attacker, terra::core::Combatant& defender,
        const terra::core::CombatSkill& skill, terra::core::CombatAction reaction,
        const terra::core::CombatSkill* reactionSkill, double damageScale) {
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
    const double scale = std::clamp(damageScale, 0.0, 1.0);
    core::CombatSkill scaledSkill = skill;
    scaledSkill.physicalDamage *= bloodDelta(attacker);
    scaledSkill.soulDamage *= bloodDelta(attacker);
    std::optional<core::CombatSkill> scaledReaction;
    const core::CombatSkill* reactionPtr = reactionSkill;
    if (reactionSkill != nullptr) {
        scaledReaction = *reactionSkill;
        const double defenderDelta = bloodDelta(defender);
        scaledReaction->physicalDefense *= defenderDelta;
        scaledReaction->soulDefense *= defenderDelta;
        scaledReaction->physicalParry *= defenderDelta;
        scaledReaction->soulParry *= defenderDelta;
        scaledReaction->physicalEvade *= defenderDelta;
        scaledReaction->soulEvade *= defenderDelta;
        reactionPtr = &*scaledReaction;
    }
    pendingBlood_.skill = &scaledSkill;
    pendingBlood_.attacker = &attacker;
    auto result = reactToAttack(defender, attacker, reaction,
        scaledSkill.physicalDamage * scale, scaledSkill.soulDamage * scale, reactionPtr);
    pendingBlood_.skill = nullptr;
    pendingBlood_.attacker = nullptr;
    result.bleedApplied = pendingBlood_.bleedApplied;
    result.toxinApplied = pendingBlood_.toxinApplied;
    result.toxinAppliedType = pendingBlood_.toxinAppliedType;
    result.bloodCostSelf = pendingBlood_.bloodCostSelf;
    result.bloodRestoredSelf = pendingBlood_.bloodRestoredSelf;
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
    if (attack.defensive || !defense.defensive ||
        defense.defenseKind == "parry" || defense.defenseKind == "evade" ||
        !attacker.sharedCurrentQi || !defender.sharedCurrentQi ||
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

    const double attackerMomentumBefore = attacker.momentum;
    const int attackerFlipBefore = attacker.momentumFlipStreak;
    const int attackerPoiseBefore = attacker.consecutiveDefenses;
    const double defenderMomentumBefore = defender.momentum;
    const int defenderPoiseBefore = defender.consecutiveDefenses;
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
    const double actionScale = std::clamp(damageScale, 0.0, 1.0);
    const double momentumBonus =
        std::clamp(attacker.momentum, 0.0, balance_.combat.momentumCap) *
            balance_.combat.momentumPerPoint +
        std::min(attacker.momentumFlipStreak,
            std::max(0, balance_.combat.momentumFlipMaxStreak)) *
            balance_.combat.momentumFlipBonusPerStreak;
    const double momentumMultiplier = 1.0 + momentumBonus;
    const double scale = std::clamp(damageScale, 0.0, 1.0) *
        (1.0 + std::clamp(attacker.momentum, 0.0, balance_.combat.momentumCap) *
            balance_.combat.momentumPerPoint +
            std::min(attacker.momentumFlipStreak,
                std::max(0, balance_.combat.momentumFlipMaxStreak)) *
                balance_.combat.momentumFlipBonusPerStreak);
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const NodeArmorStats armor = combatantArmorForNode(defender, actualTarget);
    const double defensePhysical = totalBodyDefense(defender, actualTarget);
    const double defenseSoul = totalSoulDefense(defender, actualTarget);
    const double defenderPoise = poiseBonus(balance_, defender);
    const double armorPhysicalFlat = armor.physicalFlatDefense;
    const double armorSoulFlat = armor.soulFlatDefense;
    const double specialSoul = defender.specialSoulDefenseBonus;
    const double elementMultiplier = elementalDamageMultiplier(defender, attack.elementId);
    const double attackerDelta = bloodDelta(attacker);
    const double defenderDelta = bloodDelta(defender);
    const double physical = std::max(0.0,
        attack.physicalDamage * attackerDelta - defensePhysical * defenderDelta -
        defense.physicalDefense * defenderDelta) * scale *
        elementMultiplier;
    const double soul = std::max(0.0,
        attack.soulDamage * attackerDelta - defenseSoul * defenderDelta -
        defense.soulDefense * defenderDelta) * scale * elementMultiplier;
    pendingBlood_.skill = &attack;
    pendingBlood_.attacker = &attacker;
    const auto damage = applyDamage(defender, physical, soul, actualTarget);
    pendingBlood_.skill = nullptr;
    pendingBlood_.attacker = nullptr;
    if (damage.physicalApplied > 0.0 || damage.soulApplied > 0.0) onAttackLanded(attacker, defender);
    else onAttackFailed(attacker, defender);
    std::string message = defender.alive ? defense.name + " absorbs the attack."
                                         : defender.name + " is defeated.";
    if (redirected)
        message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
            " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
    appendTargetFallback(message, damage, actualTarget);
    const bool critical = defender.anatomyCritical.contains(actualTarget) &&
        defender.anatomyCritical.at(actualTarget);
    std::ostringstream detail;
    detail << "Attack vs Defense: " << attacker.name << " -> " << defender.name
        << " [" << defense.name << "]\n";
    detail << "Costs: " << attack.name << " - " << costText(attack) << " | "
        << defense.name << " - " << costText(defense) << "\n";
    detail << "Attack: base " << number(attack.physicalDamage) << " physical / "
        << number(attack.soulDamage) << " soul\n";
    appendAttackerOutputLine(detail, attacker, attackerMomentumBefore);
    appendScalingLine(detail, actionScale, momentumMultiplier, attackerMomentumBefore,
        attackerFlipBefore);
    appendElementLine(detail, defender, attack.elementId, elementMultiplier);
    appendDefenseLine(detail, combatantNodePhysicalDefense(defender, actualTarget),
        armorPhysicalFlat, defenderPoise,
        defense.physicalDefense, defensePhysical,
        combatantNodeSoulDefense(defender, actualTarget), armorSoulFlat,
        specialSoul, defense.soulDefense, defenseSoul);
    appendTargetLine(detail, defender, attacker.targetAnatomy, actualTarget, redirected,
        damage.targetMultiplier, critical);
    detail << "Pre-armor: " << number(damage.physicalBeforeArmor) << " physical / "
        << number(damage.soulBeforeArmor) << " soul\n";
    appendArmorLines(detail, defender, damage);
    appendAppliedLine(detail, defender, damage);
    appendMomentumPoiseLine(detail, attacker, attackerMomentumBefore, attackerPoiseBefore,
        defender, defenderMomentumBefore, defenderPoiseBefore);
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
    result.spillNode = damage.spillNode;
    result.spillAmount = damage.spillAmount;
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = critical;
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
    if (!skill.defensive || skill.defenseKind == "parry" || skill.defenseKind == "evade" ||
        !defender.sharedCurrentQi || *defender.sharedCurrentQi < skill.qiCost ||
        defender.physicalStamina < skill.staminaCost)
        return {"Defense unavailable: wrong type or insufficient resources.", 0, 0, false, false};
    const double attackerMomentumBefore = attacker.momentum;
    const int attackerPoiseBefore = attacker.consecutiveDefenses;
    const double defenderMomentumBefore = defender.momentum;
    const int defenderPoiseBefore = defender.consecutiveDefenses;
    *defender.sharedCurrentQi -= skill.qiCost;
    defender.physicalStamina -= skill.staminaCost;
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const double incomingPhysicalDamageValue = incomingPhysical(attacker, incomingPhysicalDamage);
    const double incomingSoulDamageValue = std::max(0.0, incomingSoulDamage);
    const NodeArmorStats defenseArmor = combatantArmorForNode(defender, actualTarget);
    const double defensePhysical = totalBodyDefense(defender, actualTarget);
    const double defenseSoul = totalSoulDefense(defender, actualTarget);
    const double defenderPoise = poiseBonus(balance_, defender);
    const double armorPhysicalFlat = defenseArmor.physicalFlatDefense;
    const double armorSoulFlat = defenseArmor.soulFlatDefense;
    const double specialSoul = defender.specialSoulDefenseBonus;
    const double physical = std::max(0.0,
        incomingPhysicalDamageValue - defensePhysical - skill.physicalDefense);
    const double soul = std::max(0.0,
        incomingSoulDamageValue - defenseSoul - skill.soulDefense);
    const auto damage = applyDamage(defender, physical, soul, actualTarget);
    if (damage.physicalApplied > 0.0 || damage.soulApplied > 0.0) onAttackLanded(attacker, defender);
    else onAttackFailed(attacker, defender);
    std::string message = defender.alive ? skill.name + " mitigates the incoming attack."
                                         : defender.name + " is defeated.";
    if (redirected)
        message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
            " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
    appendTargetFallback(message, damage, actualTarget);
    const bool critical = defender.anatomyCritical.contains(actualTarget) &&
        defender.anatomyCritical.at(actualTarget);
    std::ostringstream detail;
    detail << "Defensive Skill: " << defender.name << " vs " << attacker.name
        << " [" << skill.name << "]\n";
    detail << "Cost: " << costText(skill) << "\n";
    detail << "Incoming: " << number(incomingPhysicalDamageValue) << " physical / "
        << number(incomingSoulDamageValue) << " soul\n";
    appendDefenseLine(detail, combatantNodePhysicalDefense(defender, actualTarget),
        armorPhysicalFlat, defenderPoise,
        skill.physicalDefense, defensePhysical,
        combatantNodeSoulDefense(defender, actualTarget), armorSoulFlat,
        specialSoul, skill.soulDefense, defenseSoul);
    appendTargetLine(detail, defender, attacker.targetAnatomy, actualTarget, redirected,
        damage.targetMultiplier, critical);
    detail << "Pre-armor: " << number(damage.physicalBeforeArmor) << " physical / "
        << number(damage.soulBeforeArmor) << " soul\n";
    appendArmorLines(detail, defender, damage);
    appendAppliedLine(detail, defender, damage);
    appendMomentumPoiseLine(detail, attacker, attackerMomentumBefore, attackerPoiseBefore,
        defender, defenderMomentumBefore, defenderPoiseBefore);
    core::CombatResult result;
    result.message = message;
    result.physicalDamage = damage.physicalApplied;
    result.soulDamage = damage.soulApplied;
    result.combatEnded = !defender.alive;
    result.succeeded = damage.physicalApplied <= 0.0 && damage.soulApplied <= 0.0;
    result.attackConnected = false;
    result.defenseApplied = true;
    result.detail = detail.str();
    result.anatomyNode = damage.node;
    result.spillNode = damage.spillNode;
    result.spillAmount = damage.spillAmount;
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = critical;
    result.redirected = redirected;
    result.physicalBeforeArmor = damage.physicalBeforeArmor;
    result.soulBeforeArmor = damage.soulBeforeArmor;
    result.physicalAbsorbed = damage.physicalAbsorbed;
    result.soulAbsorbed = damage.soulAbsorbed;
    return result;
}

terra::core::CombatResult CombatEngine::useQuickDefense(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, const terra::core::CombatSkill& skill,
        double incomingPhysicalDamage, double incomingSoulDamage) {
    if (!skill.defensive || skill.defenseKind == "parry" || skill.defenseKind == "evade")
        return {"Quick Defense requires a learned guard/defensive skill.", 0, 0, false, false};
    if (!skill.anatomyUsable)
        return {skill.anatomyBlockReason.empty() ? "Required anatomy is too injured."
                                                 : skill.anatomyBlockReason, 0, 0, false, false};
    if (!defender.sharedCurrentQi || *defender.sharedCurrentQi < skill.qiCost ||
        defender.physicalStamina < skill.staminaCost)
        return {"Quick Defense failed: insufficient Qi or stamina.", 0, 0, false, false};
    const double attackerMomentumBefore = attacker.momentum;
    const int attackerPoiseBefore = attacker.consecutiveDefenses;
    const double defenderMomentumBefore = defender.momentum;
    const int defenderPoiseBefore = defender.consecutiveDefenses;
    const double incomingPhysicalDamageValue = incomingPhysical(attacker, incomingPhysicalDamage);
    const double incomingSoulDamageValue = std::max(0.0, incomingSoulDamage);
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const NodeArmorStats quickArmor = combatantArmorForNode(defender, actualTarget);
    const double defensePhysical = totalBodyDefense(defender, actualTarget);
    const double defenseSoul = totalSoulDefense(defender, actualTarget);
    const double defenderPoise = poiseBonus(balance_, defender);
    const double armorPhysicalFlat = quickArmor.physicalFlatDefense;
    const double armorSoulFlat = quickArmor.soulFlatDefense;
    const double specialSoul = defender.specialSoulDefenseBonus;
    const double effectiveness = balance_.combat.quickDefenseEffectiveness;
    *defender.sharedCurrentQi -= skill.qiCost;
    defender.physicalStamina -= skill.staminaCost;
    const double defenderDexterity = meanCombatantOutput(defender, false);
    const double attackerDexterity = meanCombatantOutput(attacker, false);
    const double dexRatio = defenderDexterity / std::max(0.01, attackerDexterity);
    if (dexRatio < skill.quickDefenseAttributeRequirement) {
        auto failed = performBasicDefense(defender, incomingPhysicalDamageValue,
            incomingSoulDamageValue, actualTarget);
        if (failed.physicalDamage > 0.0 || failed.soulDamage > 0.0) onAttackLanded(attacker, defender);
        else onAttackFailed(attacker, defender);
        failed.succeeded = false;
        failed.attackConnected = true;
        failed.defenseApplied = false;
        failed.message = "Quick Defense failed its Dexterity check; " + failed.message;
        if (redirected)
            failed.message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
                " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
        std::ostringstream detail;
        detail << "Quick Defense: " << defender.name << " vs " << attacker.name
            << " [" << skill.name << "]\n";
        detail << "Cost: " << costText(skill) << "\n";
        detail << "Dexterity check: " << number(defenderDexterity) << " / "
            << number(attackerDexterity) << " = x" << number(dexRatio) << " vs required x"
            << number(skill.quickDefenseAttributeRequirement)
            << " -> FAILED (fell back to basic defense)\n";
        detail << detailWithoutTitle(failed.detail);
        appendMomentumPoiseLine(detail, attacker, attackerMomentumBefore, attackerPoiseBefore,
            defender, defenderMomentumBefore, defenderPoiseBefore);
        failed.detail = detail.str();
        failed.redirected = redirected;
        return failed;
    }
    const double effectivePhysicalDefense = skill.physicalDefense * effectiveness;
    const double effectiveSoulDefense = skill.soulDefense * effectiveness;
    const double physical = std::max(0.0,
        incomingPhysicalDamageValue - defensePhysical - effectivePhysicalDefense);
    const double soul = std::max(0.0,
        incomingSoulDamageValue - defenseSoul - effectiveSoulDefense);
    const auto damage = applyDamage(defender, physical, soul, actualTarget);
    if (damage.physicalApplied > 0.0 || damage.soulApplied > 0.0)
        onDefenseSucceeded(defender, balance_.combat.momentumDefenseGain);
    else
        onAttackFailed(attacker, defender);
    std::string message = defender.alive
        ? "Quick Defense succeeded using " + skill.name + " at half strength."
        : defender.name + " is defeated.";
    if (redirected)
        message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
            " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
    appendTargetFallback(message, damage, actualTarget);
    const bool critical = defender.anatomyCritical.contains(actualTarget) &&
        defender.anatomyCritical.at(actualTarget);
    std::ostringstream detail;
    detail << "Quick Defense: " << defender.name << " vs " << attacker.name
        << " [" << skill.name << "]\n";
    detail << "Cost: " << costText(skill) << "\n";
    detail << "Dexterity check: " << number(defenderDexterity) << " / "
        << number(attackerDexterity) << " = x" << number(dexRatio) << " vs required x"
        << number(skill.quickDefenseAttributeRequirement) << " -> PASSED\n";
    detail << "Effectiveness: x" << number(effectiveness) << " -> technique defense "
        << number(effectivePhysicalDefense) << " physical / " << number(effectiveSoulDefense)
        << " soul\n";
    detail << "Incoming: " << number(incomingPhysicalDamageValue) << " physical / "
        << number(incomingSoulDamageValue) << " soul\n";
    appendDefenseLine(detail, combatantNodePhysicalDefense(defender, actualTarget),
        armorPhysicalFlat, defenderPoise,
        effectivePhysicalDefense, defensePhysical,
        combatantNodeSoulDefense(defender, actualTarget), armorSoulFlat,
        specialSoul, effectiveSoulDefense, defenseSoul);
    appendTargetLine(detail, defender, attacker.targetAnatomy, actualTarget, redirected,
        damage.targetMultiplier, critical);
    detail << "Pre-armor: " << number(damage.physicalBeforeArmor) << " physical / "
        << number(damage.soulBeforeArmor) << " soul\n";
    appendArmorLines(detail, defender, damage);
    appendAppliedLine(detail, defender, damage);
    appendMomentumPoiseLine(detail, attacker, attackerMomentumBefore, attackerPoiseBefore,
        defender, defenderMomentumBefore, defenderPoiseBefore);
    core::CombatResult result;
    result.message = message;
    result.physicalDamage = damage.physicalApplied;
    result.soulDamage = damage.soulApplied;
    result.combatEnded = !defender.alive;
    result.succeeded = true;
    result.attackConnected = true;
    result.defenseApplied = true;
    result.detail = detail.str();
    result.anatomyNode = damage.node;
    result.spillNode = damage.spillNode;
    result.spillAmount = damage.spillAmount;
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = critical;
    result.redirected = redirected;
    result.physicalBeforeArmor = damage.physicalBeforeArmor;
    result.soulBeforeArmor = damage.soulBeforeArmor;
    result.physicalAbsorbed = damage.physicalAbsorbed;
    result.soulAbsorbed = damage.soulAbsorbed;
    return result;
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
    const double incomingPhysicalValue = std::max(0.0, incomingPhysicalDamage);
    const double incomingSoulValue = std::max(0.0, incomingSoulDamage);
    const std::string resolvedNode = isAimableAnatomyTarget(defender, anatomyNode)
        ? anatomyNode : deterministicAnatomyTarget(defender);
    const NodeArmorStats basicArmor = combatantArmorForNode(defender, resolvedNode);
    const double defensePhysical = totalBodyDefense(defender, resolvedNode);
    const double defenseSoul = totalSoulDefense(defender, resolvedNode);
    const double defenderPoise = poiseBonus(balance_, defender);
    const double armorPhysicalFlat = basicArmor.physicalFlatDefense;
    const double armorSoulFlat = basicArmor.soulFlatDefense;
    const double specialSoul = defender.specialSoulDefenseBonus;
    const double physical = std::max(0.0, incomingPhysicalValue - defensePhysical);
    const double soul = std::max(0.0, incomingSoulValue - defenseSoul);
    const auto damage = applyDamage(defender, physical, soul, anatomyNode);
    std::string message = defender.alive
        ? "Basic defense takes the full attack against natural defenses."
        : defender.name + " is defeated.";
    appendTargetFallback(message, damage, anatomyNode);
    const bool critical = defender.anatomyCritical.contains(damage.node) &&
        defender.anatomyCritical.at(damage.node);
    std::ostringstream detail;
    detail << "Basic Defense: " << defender.name << "\n";
    detail << "Incoming: " << number(incomingPhysicalValue) << " physical / "
        << number(incomingSoulValue) << " soul\n";
    appendDefenseLine(detail, combatantNodePhysicalDefense(defender, resolvedNode),
        armorPhysicalFlat, defenderPoise, 0.0,
        defensePhysical, combatantNodeSoulDefense(defender, resolvedNode), armorSoulFlat,
        specialSoul, 0.0, defenseSoul);
    appendTargetLine(detail, defender, anatomyNode, damage.node, false,
        damage.targetMultiplier, critical);
    detail << "Pre-armor: " << number(damage.physicalBeforeArmor) << " physical / "
        << number(damage.soulBeforeArmor) << " soul\n";
    appendArmorLines(detail, defender, damage);
    appendAppliedLine(detail, defender, damage);
    core::CombatResult result;
    result.message = message;
    result.physicalDamage = damage.physicalApplied;
    result.soulDamage = damage.soulApplied;
    result.combatEnded = !defender.alive;
    result.succeeded = damage.physicalApplied <= 0.0 && damage.soulApplied <= 0.0;
    result.attackConnected = true;
    result.defenseApplied = false;
    result.detail = detail.str();
    result.anatomyNode = damage.node;
    result.spillNode = damage.spillNode;
    result.spillAmount = damage.spillAmount;
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = critical;
    result.physicalBeforeArmor = damage.physicalBeforeArmor;
    result.soulBeforeArmor = damage.soulBeforeArmor;
    result.physicalAbsorbed = damage.physicalAbsorbed;
    result.soulAbsorbed = damage.soulAbsorbed;
    return result;
}

double CombatEngine::reactionContestChance(double rating, double pressure,
                                            double floorChance, double capChance) const {
    const double safeRating = std::max(1.0e-6, rating);
    const double safePressure = std::max(1.0e-6, pressure);
    const double exponent = std::clamp(balance_.combat.reactionLogisticK *
        std::log(safeRating / safePressure), -60.0, 60.0);
    const double logistic = 1.0 / (1.0 + std::exp(-exponent));
    const double low = std::clamp(floorChance, 0.0, 1.0);
    const double high = std::clamp(capChance, 0.0, 1.0);
    return std::clamp(low + (high - low) * logistic, 0.0, 1.0);
}

ReactionChancePreview CombatEngine::previewReaction(
        const terra::core::Combatant& defender, const terra::core::Combatant& attacker,
        terra::core::CombatAction reaction, double physical, double soul,
        const terra::core::CombatSkill* reactionSkill) const {
    ReactionChancePreview preview;
    const bool parry = reaction == terra::core::CombatAction::Parry;
    const bool evade = reaction == terra::core::CombatAction::Evade;
    if (!parry && !evade) return preview;
    const std::string expectedKind = parry ? "parry" : "evade";
    preview.usesTechnique = reactionSkill != nullptr &&
        reactionSkill->defenseKind == expectedKind;
    const double rawPhysical = std::max(0.0, incomingPhysical(attacker, physical));
    const double rawSoul = std::max(0.0, soul);
    preview.physicalActive = rawPhysical > 0.0;
    preview.soulActive = rawSoul > 0.0;
    preview.physicalRating = preview.usesTechnique
        ? (parry ? reactionSkill->physicalParry : reactionSkill->physicalEvade) : 0.0;
    preview.soulRating = preview.usesTechnique
        ? (parry ? reactionSkill->soulParry : reactionSkill->soulEvade) : 0.0;
    const double effectiveAttackSpeed = std::max(0.01,
        std::max(0.0, attacker.speed) + std::max(0.0, attacker.momentum));
    const double speedNorm = std::max(0.01, effectiveAttackSpeed / 5.0);
    const double baselinePhysical = std::max(0.001, balance_.combat.baselinePhysicalDamage);
    const double baselineSoul = std::max(0.001, balance_.combat.baselineSoulDamage);
    const double impactNorm = std::max(0.01, rawPhysical / baselinePhysical);
    const double parrySpeedWeight = std::clamp(
        balance_.combat.reactionParrySpeedWeight, 0.0, 1.0);
    preview.physicalPressure = parry
        ? 5.0 * std::pow(speedNorm, parrySpeedWeight) *
            std::pow(impactNorm, 1.0 - parrySpeedWeight)
        : 5.0 * speedNorm;
    const double soulNorm = std::max(0.01, effectiveSoulSeaOutput(attacker) / 5.0);
    const double attackSoulNorm = std::max(0.01, rawSoul / baselineSoul);
    const double soulWeight = std::clamp(
        balance_.combat.reactionSoulPressureSoulWeight, 0.0, 1.0);
    preview.soulPressure = 5.0 *
        std::pow(soulNorm, soulWeight) * std::pow(attackSoulNorm, 1.0 - soulWeight);
    const double trainedFloor = parry ? balance_.combat.trainedParryChanceFloor
                                      : balance_.combat.trainedEvadeChanceFloor;
    const double trainedCap = parry ? balance_.combat.trainedParryChanceCap
                                    : balance_.combat.trainedEvadeChanceCap;
    preview.physicalChance = preview.physicalRating > 0.0
        ? reactionContestChance(preview.physicalRating, preview.physicalPressure,
                                trainedFloor, trainedCap)
        : std::clamp(parry
            ? balance_.combat.untrainedParryChance * armsCondition(defender)
            : balance_.combat.untrainedEvadeChance * legsCondition(defender),
            0.0, 1.0);
    preview.soulChance = preview.soulRating > 0.0
        ? reactionContestChance(preview.soulRating, preview.soulPressure,
                                trainedFloor, trainedCap) : 0.0;
    return preview;
}

terra::core::CombatResult CombatEngine::resolveReaction(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, terra::core::CombatAction reaction, double physical,
        double soul, const terra::core::CombatSkill* reactionSkill) {
    const double rawPhysical = incomingPhysical(attacker, physical);
    const double rawSoul = std::max(0.0, soul);
    const double attackerMomentumBefore = attacker.momentum;
    const int attackerPoiseBefore = attacker.consecutiveDefenses;
    const double defenderMomentumBefore = defender.momentum;
    const int defenderPoiseBefore = defender.consecutiveDefenses;
    bool redirected = false;
    const std::string actualTarget = resolveTargetedNode(attacker, defender,
        attacker.targetAnatomy, redirected);
    const auto annotate = [&](terra::core::CombatResult result) {
        if (redirected) {
            result.message += " The strike at " + anatomyName(defender, attacker.targetAnatomy) +
                " went wide and landed on " + anatomyName(defender, actualTarget) + " instead.";
            result.redirected = true;
        }
        return result;
    };
    const auto settleBasic = [&](terra::core::CombatResult result,
                                 const std::string& reactionLabel) {
        if (result.physicalDamage > 0.0 || result.soulDamage > 0.0)
            onAttackLanded(attacker, defender);
        else
            onAttackFailed(attacker, defender);
        result.succeeded = result.physicalDamage <= 0.0 && result.soulDamage <= 0.0;
        std::ostringstream detail;
        detail << "Reaction (" << reactionLabel << "): " << defender.name << " vs "
            << attacker.name << "\n";
        detail << "Reaction: " << reactionLabel
            << " -> basic defense against the full incoming attack\n";
        detail << detailWithoutTitle(result.detail);
        appendMomentumPoiseLine(detail, attacker, attackerMomentumBefore, attackerPoiseBefore,
            defender, defenderMomentumBefore, defenderPoiseBefore);
        result.detail = detail.str();
        return annotate(result);
    };

    if (reaction == terra::core::CombatAction::Endure || reaction == terra::core::CombatAction::Defend) {
        const std::string label = reaction == terra::core::CombatAction::Endure ? "Endure" : "Defend";
        return settleBasic(performBasicDefense(defender, rawPhysical, rawSoul, actualTarget), label);
    }
    if (reaction == terra::core::CombatAction::QuickDefense)
        return {"Choose a learned defensive technique for Quick Defense.", 0, 0, false, false, false};

    const bool parry = reaction == terra::core::CombatAction::Parry;
    const bool evade = reaction == terra::core::CombatAction::Evade;
    if (!parry && !evade)
        return settleBasic(performBasicDefense(defender, rawPhysical, rawSoul, actualTarget),
            "Basic Defense");

    const std::string expectedKind = parry ? "parry" : "evade";
    const bool techniqueMatches = reactionSkill != nullptr &&
        reactionSkill->defenseKind == expectedKind;
    const bool techniqueAffordable = techniqueMatches && canAfford(defender, *reactionSkill);
    bool useTechnique = false;
    if (techniqueMatches && techniqueAffordable) {
        spendSkillCost(defender, *reactionSkill);
        useTechnique = true;
    }
    const auto preview = previewReaction(defender, attacker, reaction, rawPhysical, rawSoul,
        useTechnique ? reactionSkill : nullptr);
    const bool physicalActive = preview.physicalActive;
    const bool soulActive = preview.soulActive;
    const bool physicalSuccess = physicalActive && check(rngRef(), preview.physicalChance);
    const bool soulSuccess = soulActive && check(rngRef(), preview.soulChance);
    const bool anySuccess = physicalSuccess || soulSuccess;
    const double fraction = parry ? balance_.combat.parryDamageFraction
                                  : balance_.combat.evadeDamageFraction;
    const NodeArmorStats reactionArmor = combatantArmorForNode(defender, actualTarget);
    const double defensePhysical = totalBodyDefense(defender, actualTarget);
    const double defenseSoul = totalSoulDefense(defender, actualTarget);
    const double defenderPoise = poiseBonus(balance_, defender);
    const double armorPhysicalFlat = reactionArmor.physicalFlatDefense;
    const double armorSoulFlat = reactionArmor.soulFlatDefense;
    const double specialSoul = defender.specialSoulDefenseBonus;
    const double postPhysical = std::max(0.0, rawPhysical - defensePhysical);
    const double postSoul = std::max(0.0, rawSoul - defenseSoul);
    const double takenPhysical = physicalSuccess ? postPhysical * fraction : postPhysical;
    const double takenSoul = soulSuccess ? postSoul * fraction : postSoul;
    const auto damage = applyDamage(defender, takenPhysical, takenSoul, actualTarget);
    const bool damageApplied = damage.physicalApplied > 0.0 || damage.soulApplied > 0.0;
    if (!damageApplied)
        onAttackFailed(attacker, defender);
    else if (anySuccess)
        onDefenseSucceeded(defender, parry ? balance_.combat.parryMomentumGain
                                           : balance_.combat.momentumDefenseGain);
    else
        onAttackLanded(attacker, defender);

    std::string message = useTechnique ? reactionSkill->name : (parry ? "Untrained parry" : "Untrained evade");
    if (anySuccess) {
        if (!damageApplied) {
            message += parry
                ? " succeeded; the blow was fully defended and the attacker's momentum builds."
                : " succeeded; the attack missed and the attacker's momentum builds.";
        } else {
            message += parry
                ? " succeeded; momentum surged for the next exchange."
                : " succeeded; part of the incoming attack was avoided.";
        }
        if (physicalActive && soulActive && !(physicalSuccess && soulSuccess))
            message += physicalSuccess ? " The physical component was defended; the soul component got through."
                                       : " The soul component was defended; the physical component got through.";
    } else {
        message += parry ? " failed: the incoming attack was not parried."
                         : " failed: the incoming attack was not avoided.";
    }
    if (!defender.alive) message = defender.name + " is defeated.";
    appendTargetFallback(message, damage, actualTarget);
    const bool critical = defender.anatomyCritical.contains(actualTarget) &&
        defender.anatomyCritical.at(actualTarget);
    const std::string reactionLabel = useTechnique ? reactionSkill->name
        : (parry ? "Untrained parry" : "Untrained evade");
    std::ostringstream detail;
    detail << "Reaction (" << (parry ? "Parry" : "Evade") << "): " << defender.name
        << " vs " << attacker.name << " [" << reactionLabel << "]\n";
    detail << "Reaction: " << reactionLabel;
    if (useTechnique)
        detail << " (" << expectedKind << ", cost " << costText(*reactionSkill) << ")";
    else if (techniqueMatches && !techniqueAffordable)
        detail << " (matching " << expectedKind << " technique unavailable - insufficient resources)";
    else
        detail << " (no matching " << expectedKind << " technique - untrained fallback)";
    detail << "\n";
    detail << "Incoming: " << number(rawPhysical) << " physical / " << number(rawSoul)
        << " soul\n";
    if (physicalActive) {
        detail << "Physical contest: ";
        if (preview.physicalRating > 0.0)
            detail << "rating " << number(preview.physicalRating) << " vs pressure "
                << number(preview.physicalPressure) << " = " << percentText(preview.physicalChance);
        else
            detail << "untrained chance " << percentText(preview.physicalChance);
        detail << " -> " << (physicalSuccess ? "SUCCESS" : "FAIL") << "\n";
    } else {
        detail << "Physical contest: inactive\n";
    }
    if (soulActive) {
        detail << "Soul contest: ";
        if (preview.soulRating > 0.0)
            detail << "rating " << number(preview.soulRating) << " vs pressure "
                << number(preview.soulPressure) << " = " << percentText(preview.soulChance);
        else
            detail << "untrained fallback cannot defend (" << percentText(preview.soulChance) << ")";
        detail << " -> " << (soulSuccess ? "SUCCESS" : "FAIL") << "\n";
    } else {
        detail << "Soul contest: inactive\n";
    }
    detail << "Damage fraction: " << percentText(fraction)
        << " of post-defense damage on a successful component\n";
    appendDefenseLine(detail, combatantNodePhysicalDefense(defender, actualTarget),
        armorPhysicalFlat, defenderPoise, 0.0,
        defensePhysical, combatantNodeSoulDefense(defender, actualTarget), armorSoulFlat,
        specialSoul, 0.0, defenseSoul);
    detail << "Post-defense: " << number(postPhysical) << " physical / " << number(postSoul)
        << " soul | after reaction: " << number(takenPhysical) << " physical / "
        << number(takenSoul) << " soul\n";
    appendTargetLine(detail, defender, attacker.targetAnatomy, actualTarget, redirected,
        damage.targetMultiplier, critical);
    detail << "Pre-armor: " << number(damage.physicalBeforeArmor) << " physical / "
        << number(damage.soulBeforeArmor) << " soul\n";
    appendArmorLines(detail, defender, damage);
    appendAppliedLine(detail, defender, damage);
    appendMomentumPoiseLine(detail, attacker, attackerMomentumBefore, attackerPoiseBefore,
        defender, defenderMomentumBefore, defenderPoiseBefore);
    core::CombatResult result;
    result.message = message;
    result.physicalDamage = damage.physicalApplied;
    result.soulDamage = damage.soulApplied;
    result.combatEnded = !defender.alive;
    result.playerEscaped = false;
    result.succeeded = anySuccess;
    result.attackConnected = false;
    result.defenseApplied = useTechnique && preview.usesTechnique &&
        ((physicalActive && preview.physicalRating > 0.0) ||
         (soulActive && preview.soulRating > 0.0));
    result.detail = detail.str();
    result.anatomyNode = actualTarget;
    result.spillNode = damage.spillNode;
    result.spillAmount = damage.spillAmount;
    result.targetMultiplier = damage.targetMultiplier;
    result.critical = critical;
    result.physicalBeforeArmor = damage.physicalBeforeArmor;
    result.soulBeforeArmor = damage.soulBeforeArmor;
    result.physicalAbsorbed = damage.physicalAbsorbed;
    result.soulAbsorbed = damage.soulAbsorbed;
    result.redirected = redirected;
    result.missed = !anySuccess && defender.alive;
    result.blocked = !anySuccess && defender.alive;
    return annotate(result);
}

terra::core::CombatResult CombatEngine::reactToAttack(terra::core::Combatant& defender,
        terra::core::Combatant& attacker, terra::core::CombatAction reaction,
        double incomingPhysicalDamage, double incomingSoulDamage,
        const terra::core::CombatSkill* reactionSkill) {
    return resolveReaction(defender, attacker, reaction, incomingPhysicalDamage,
                           incomingSoulDamage, reactionSkill);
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
