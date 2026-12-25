#include "DerivedStatsEngine.h"

#include "CombatSpeedRules.h"
#include "CultivationEngine.h"
#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {
double attribute(const core::Character& character, const std::string& id) {
    return core::effectiveAttributeValue(character, id);
}

double gradeMultiplier(const registry::GameDataRegistry& data, const std::string& gradeId) {
    if (const auto* grade = data.grade(gradeId)) return grade->growthMultiplier;
    return 1.0;
}

double methodRecoveryMultiplier(const registry::GameDataRegistry& data,
                                const config::BalanceConfig& balance,
                                const core::CultivationState& state) {
    for (const auto& method : state.methods) {
        if (!method.activelyCultivated) continue;
        double talent = method.talentMultiplier;
        if (talent <= 0.0) {
            const auto* definition = data.method(method.id);
            talent = definition ? methodTalentFallback(balance, definition->grade) : 1.0;
        }
        return talent * method.qiRecoveryMultiplier;
    }
    return balance.cultivation.noActiveMethodCultivationMultiplier;
}

double nodeStrengthForDefense(const core::Character& character,
                              const core::AnatomyNodeState& node) {
    if (node.strengthOutput > 0.0) return node.strengthOutput;
    return core::effectiveAttributeValue(character, "strength");
}

double allocationFor(const core::AnatomyNodeState& node) {
    if (node.defenseAllocation >= 0.0) return std::max(0.0, node.defenseAllocation);
    return std::max(0.0, core::defaultAnatomyDefenseAllocation(node.id));
}

double baseNodeBodyDefense(const core::Character& character,
                           const core::AnatomyNodeState& node,
                           const config::BalanceConfig& balance) {
    if (node.soulNode || !node.healthPool || node.meridianChannel) return 0.0;
    const double allocation = allocationFor(node);
    if (allocation <= 0.0) return 0.0;
    // Health-derived Constitution: maximumIntegrity / 5.0 mirrors the
    // presentation Constitution mean, but is evaluated for this node only.
    const double nodeConstitution = std::max(0.0, node.maximumIntegrity) / 5.0;
    const double pool = nodeConstitution * balance.derived.bodyDefenseConstitution +
        nodeStrengthForDefense(character, node) * balance.derived.bodyDefenseStrength;
    return std::max(0.0, pool) * allocation;
}

double baseNodeSoulDefense(const core::Character& character,
                           const core::AnatomyNodeState& node,
                           const config::BalanceConfig& balance) {
    if (!node.healthPool || node.meridianChannel) return 0.0;
    const double allocation = allocationFor(node);
    if (allocation <= 0.0) return 0.0;
    const double essence = attribute(character, "spiritual_essence");
    const double divineSense = node.soulNode && node.soulOutput > 0.0
        ? node.soulOutput : attribute(character, "divine_sense");
    const double pool = divineSense * balance.derived.soulDefenseDivineSense +
        essence * balance.derived.soulDefenseEssence;
    return std::max(0.0, pool) * allocation;
}
}

DerivedStatsEngine::DerivedStatsEngine(const registry::GameDataRegistry& data,
                                       const config::BalanceConfig& balance)
    : data_(data), balance_(balance) {}

DerivedStats computeDerived(const registry::GameDataRegistry& data, const config::BalanceConfig& balance,
                            const core::Character& character) {
    DerivedStats stats;
    const double strength = attribute(character, "strength");
    const double dexterity = attribute(character, "dexterity");
    const double constitution = attribute(character, "constitution");
    const double essence = attribute(character, "spiritual_essence");
    const double divineSense = attribute(character, "divine_sense");
    const double qiControl = attribute(character, "qi_control");
    const double insight = attribute(character, "insight");

    const double physicalEfficiency = character.anatomy.empty()
        ? 1.0 : character.anatomy.efficiency(false);
    const double soulEfficiency = character.anatomy.empty()
        ? 1.0 : character.anatomy.efficiency(true);
    const double floor = std::clamp(balance.derived.anatomyFloor, 0.0, 1.0);

    // Physical HP is an adapter scale for the anatomy-derived physical%
    // (plan v4 §2.1): no anatomy-efficiency or physicalHp-effect scaling.
    double maximumPhysicalHp = balance.derived.physicalHpBase +
        constitution * balance.derived.physicalHpConstitution +
        strength * balance.derived.physicalHpStrength;

    double maximumSoulHp = balance.derived.soulHpBase +
        essence * balance.derived.soulHpEssence +
        divineSense * balance.derived.soulHpDivineSense;
    maximumSoulHp *= std::max(floor, soulEfficiency);
    maximumSoulHp *= std::max(0.0, 1.0 + character.anatomy.effect("soulHp", true));

    stats.maximumPhysicalHp = std::max(1.0, maximumPhysicalHp);
    stats.maximumSoulHp = std::max(1.0, maximumSoulHp);

    // Per-node defense is the combat source of truth. The legacy summary
    // remains a mean for sheets, perception, and power rating. Live condition
    // is applied once per node (never again through global weighted condition
    // or limb bodyDefense effects).
    double bodyDefenseSum = 0.0;
    double soulDefenseSum = 0.0;
    int bodyDefenseCount = 0;
    int soulDefenseCount = 0;
    for (const auto& [id, node] : character.anatomy.nodes) {
        const double condition = nodeLiveCondition(character, id);
        const double bodyBase = baseNodeBodyDefense(character, node, balance);
        const double soulBase = baseNodeSoulDefense(character, node, balance);
        const double liveBody = bodyBase * condition;
        const double liveSoul = soulBase * condition;
        if (!node.soulNode && node.healthPool && !node.meridianChannel) {
            stats.anatomyBodyDefense[id] = liveBody;
            bodyDefenseSum += liveBody;
            ++bodyDefenseCount;
        }
        if (node.healthPool && !node.meridianChannel) {
            stats.anatomySoulDefense[id] = liveSoul;
            if (node.soulNode) {
                soulDefenseSum += liveSoul;
                ++soulDefenseCount;
            }
        }
    }
    double bodyDefense = bodyDefenseCount > 0
        ? bodyDefenseSum / static_cast<double>(bodyDefenseCount)
        : (constitution * balance.derived.bodyDefenseConstitution +
           strength * balance.derived.bodyDefenseStrength) * std::max(floor, physicalEfficiency);
    if (character.anatomy.empty() || bodyDefenseCount == 0)
        bodyDefense *= std::max(0.0, 1.0 + character.anatomy.effect("bodyDefense", false));
    stats.bodyDefense = std::max(0.0, bodyDefense);

    double soulDefense = 0.0;
    if (soulDefenseCount > 0) {
        soulDefense = soulDefenseSum / static_cast<double>(soulDefenseCount);
    } else {
        soulDefense = (divineSense * balance.derived.soulDefenseDivineSense +
                       essence * balance.derived.soulDefenseEssence) *
            std::max(floor, soulEfficiency);
        soulDefense *= std::max(0.0, 1.0 + character.anatomy.effect("soulDefense", true));
    }
    stats.soulDefense = std::max(0.0, soulDefense);

    stats.attackSpeed = std::max(0.1,
        (dexterity * balance.derived.attackSpeedDexterity + insight * balance.derived.attackSpeedInsight) *
        std::max(0.0, 1.0 + character.anatomy.effect("attackSpeed", false)));

    double legsCondition = 1.0;
    {
        double total = 0.0;
        int count = 0;
        for (const char* legId : {"left_leg", "right_leg"}) {
            const auto found = character.anatomy.nodes.find(legId);
            if (found == character.anatomy.nodes.end()) continue;
            total += std::clamp(found->second.integrity /
                                    std::max(0.001, found->second.maximumIntegrity),
                                0.0, 1.0);
            ++count;
        }
        if (count > 0) legsCondition = total / static_cast<double>(count);
    }
    stats.movementSpeed = std::max(0.1,
        (dexterity * balance.derived.movementDexterity + strength * balance.derived.movementStrength) *
        std::max(0.0, character.movementMultiplier) *
        (0.55 + 0.45 * legsCondition) *
        std::max(0.0, 1.0 + character.anatomy.effect("movementSpeed", false)));

    stats.qiPower = std::max(0.0, qiControl * balance.derived.qiPowerQiControl +
        character.spiritualRoot.currentValue * balance.derived.qiPowerRoot);
    stats.soulPower = std::max(0.0, divineSense * balance.derived.soulPowerDivineSenseWeight +
        essence * balance.derived.soulPowerEssenceWeight);
    stats.physicalStamina = std::max(1.0,
        attribute(character, "physical_stamina") * balance.derived.physicalStaminaMultiplier);
    stats.anatomyEfficiency = physicalEfficiency;

    double injuryPenalty = 0.0;
    for (const auto& injury : character.injuries) {
        switch (injury.severity) {
        case core::InjurySeverity::Critical:
            injuryPenalty = std::max(injuryPenalty, balance.injury.criticalStatPenalty);
            break;
        case core::InjurySeverity::Severe:
            injuryPenalty = std::max(injuryPenalty, balance.injury.severeStatPenalty);
            break;
        case core::InjurySeverity::Minor:
            injuryPenalty = std::max(injuryPenalty, balance.injury.minorStatPenalty);
            break;
        }
    }
    for (const auto& ailment : character.ailments) {
        switch (ailment.severity) {
        case core::InjurySeverity::Critical:
            injuryPenalty = std::max(injuryPenalty, balance.injury.criticalStatPenalty);
            break;
        case core::InjurySeverity::Severe:
            injuryPenalty = std::max(injuryPenalty, balance.injury.severeStatPenalty);
            break;
        case core::InjurySeverity::Minor:
            injuryPenalty = std::max(injuryPenalty, balance.injury.minorStatPenalty);
            break;
        }
    }
    const double injuryMultiplier = std::clamp(1.0 - injuryPenalty, 0.05, 1.0);
    stats.bodyDefense *= injuryMultiplier;
    stats.soulDefense *= injuryMultiplier;
    stats.attackSpeed = std::max(0.1, stats.attackSpeed * injuryMultiplier);
    stats.movementSpeed = std::max(0.1, stats.movementSpeed * injuryMultiplier);
    stats.physicalStamina = std::max(1.0, stats.physicalStamina * injuryMultiplier);

    const double rootPotential = gradeMultiplier(data, character.spiritualRoot.grade) *
        (balance.cultivation.qiRecoveryRootBase +
         std::max(0.0, character.spiritualRoot.currentValue) * balance.cultivation.qiRecoveryRootValueScale);
    const double control = balance.cultivation.qiRecoveryControlBaseline +
        std::max(0.0, qiControl) / std::max(0.001, balance.cultivation.qiRecoveryControlDivisor);
    const double perDay = rootPotential * control *
        methodRecoveryMultiplier(data, balance, character.cultivation) *
        meridianMultiplier(character);
    stats.qiRecoveryPerRound = perDay * balance.cultivation.combatRecoveryFactor;
    return stats;
}

DerivedStats DerivedStatsEngine::compute(const core::Character& character) const {
    return computeDerived(data_, balance_, character);
}

double DerivedStatsEngine::nodeBodyDefense(const core::Character& character,
                                           const std::string& nodeId) const {
    const auto found = character.anatomy.nodes.find(nodeId);
    if (found == character.anatomy.nodes.end()) return 0.0;
    return baseNodeBodyDefense(character, found->second, balance_) *
        nodeLiveCondition(character, nodeId);
}

double DerivedStatsEngine::nodeSoulDefense(const core::Character& character,
                                           const std::string& nodeId) const {
    const auto found = character.anatomy.nodes.find(nodeId);
    if (found == character.anatomy.nodes.end()) return 0.0;
    return baseNodeSoulDefense(character, found->second, balance_) *
        nodeLiveCondition(character, nodeId);
}

core::Combatant DerivedStatsEngine::makeCombatant(core::Character& character, const std::string& name) const {
    const auto derived = compute(character);
    core::Combatant combatant;
    combatant.name = name;
    combatant.maximumPhysicalHp = derived.maximumPhysicalHp;
    combatant.physicalHp = derived.maximumPhysicalHp;
    combatant.maximumSoulHp = derived.maximumSoulHp;
    combatant.soulHp = derived.maximumSoulHp;
    combatant.bodyDefense = derived.bodyDefense;
    combatant.soulDefense = derived.soulDefense;
    combatant.strength = attribute(character, "strength");
    combatant.dexterity = attribute(character, "dexterity");
    const auto speed = CombatSpeedRules::evaluate(character, data_, items_, balance_,
                                                  derived.attackSpeed);
    combatant.speed = speed.roundSpeed;
    combatant.maximumPhysicalStamina = derived.physicalStamina;
    // Start from the persistent out-of-combat stamina pool when initialized.
    combatant.physicalStamina = character.currentPhysicalStamina >= 0.0
        ? std::clamp(character.currentPhysicalStamina, 0.0, derived.physicalStamina)
        : derived.physicalStamina;
    combatant.qiRecoveryPerRound = derived.qiRecoveryPerRound;
    combatant.meridianQuality = meridianQuality(character);
    combatant.sharedCurrentQi = &character.cultivation.currentQi;
    combatant.sharedDivineSense = &character.divineSense.current;
    std::unordered_map<std::string, bool> regionIds;
    for (const auto& definition : data_.anatomyNodes())
        if (!definition.protectedBy.empty()) regionIds[definition.protectedBy] = true;
    for (const auto& [id, node] : character.anatomy.nodes) {
        if (node.healthPool) {
            combatant.anatomyHealth[id] = node.integrity;
            combatant.anatomyMaximumHealth[id] = node.maximumIntegrity;
        }
        combatant.anatomyWeights[id] = node.weight;
        combatant.anatomySoulNodes[id] = node.soulNode;
        combatant.anatomySecondary[id] = node.secondary;
        combatant.anatomyNames[id] = node.name;
        combatant.anatomyVitality[id] = node.healthPool
            ? (node.bloodNode ? 0.0
                : (node.vitalityDefined ? node.vitality
                    : (node.vitality > 0.0 ? node.vitality : core::anatomyVitalityFor(id))))
            : 0.0;
        combatant.anatomyBloodNodes[id] = node.bloodNode;
        combatant.anatomyStrengthOutputs[id] =
            (node.secondary || node.bloodNode || !node.healthPool) ? 0.0
                : (node.strengthOutput > 0.0 ? node.strengthOutput
                                             : attribute(character, "strength"));
        combatant.anatomyDexterityOutputs[id] =
            (node.secondary || node.bloodNode || !node.healthPool) ? 0.0
                : (node.dexterityOutput > 0.0 ? node.dexterityOutput
                                              : attribute(character, "dexterity"));
        combatant.anatomyVisualOutputs[id] = node.visualOutput;
        combatant.anatomyAuditoryOutputs[id] = node.auditoryOutput;
        combatant.anatomySoulOutputs[id] = node.soulOutput;
        combatant.anatomyDismembered[id] = node.dismembered;
        combatant.anatomyTargetable[id] = node.targetable;
        combatant.anatomyHealthPool[id] = node.healthPool;
        combatant.anatomyBodyDefense[id] =
            baseNodeBodyDefense(character, node, balance_);
        combatant.anatomySoulDefense[id] =
            baseNodeSoulDefense(character, node, balance_);
        const bool region = regionIds[id];
        combatant.anatomyDestroyed[id] = node.destroyed ||
            (node.healthPool && !node.soulNode && !region && !node.dismembered &&
             node.integrity <= 0.0);
        if (const auto* definition = data_.anatomyNode(id)) {
            combatant.anatomyCritical[id] = definition->critical;
            combatant.anatomyInternal[id] = definition->internal;
            combatant.anatomyProtectedByTorso[id] = definition->protectedByTorso;
            combatant.anatomyProtectedBy[id] = !node.protectedBy.empty()
                ? node.protectedBy : definition->protectedBy;
            combatant.anatomyDismemberable[id] = definition->dismemberable;
            combatant.anatomyRegion[id] = region;
            combatant.anatomyTargetingFactor[id] = definition->targetingFactor;
            combatant.anatomyTargetDamageMultiplier[id] = definition->targetingDamageMultiplier;
            combatant.anatomyTargetHitChance[id] = definition->targetingHitChance;
            combatant.anatomyTargetSpeedMultiplier[id] = definition->targetingSpeedMultiplier;
            const double condition = node.healthPool && node.maximumIntegrity > 0.0
                ? std::clamp(node.integrity / node.maximumIntegrity, 0.0, 1.0) : 0.0;
            combatant.specialEvadeBonus += definition->specialEvadeBonus * condition;
            combatant.specialParryBonus += definition->specialParryBonus * condition;
            combatant.specialSoulDefenseBonus +=
                definition->specialSoulDefenseBonus * condition;
        }
    }
    if (combatant.anatomyHealth.empty()) {
        combatant.anatomyHealth = {{"head", 100.0}, {"torso", 100.0}, {"arm", 100.0}, {"leg", 100.0}};
        combatant.anatomyMaximumHealth = combatant.anatomyHealth;
        combatant.anatomyWeights = {{"head", 2.0}, {"torso", 1.0}, {"arm", 0.5}, {"leg", 0.5}};
        combatant.anatomySoulNodes = {{"head", false}, {"torso", false}, {"arm", false}, {"leg", false}};
        combatant.anatomyTargetable = {{"head", true}, {"torso", true}, {"arm", true}, {"leg", true}};
        combatant.anatomyHealthPool = {{"head", true}, {"torso", true}, {"arm", true}, {"leg", true}};
        combatant.anatomyCritical = {{"head", true}, {"torso", false}, {"arm", false}, {"leg", false}};
        combatant.anatomyInternal = {{"head", false}, {"torso", false}, {"arm", false}, {"leg", false}};
        combatant.anatomyProtectedByTorso = {{"head", false}, {"torso", false}, {"arm", false}, {"leg", false}};
        combatant.anatomyProtectedBy.clear();
        combatant.anatomySecondary = {{"head", false}, {"torso", false}, {"arm", false}, {"leg", false}};
        combatant.anatomyDismemberable = {{"head", false}, {"torso", false}, {"arm", true}, {"leg", true}};
        combatant.anatomyRegion = {{"head", true}, {"torso", true}, {"arm", false}, {"leg", false}};
        combatant.anatomyNames = {{"head", "Head"}, {"torso", "Torso"}, {"arm", "Arm"}, {"leg", "Leg"}};
        combatant.anatomyTargetingFactor = {{"head", 0.5}, {"torso", 1.0}, {"arm", 1.0}, {"leg", 1.0}};
        combatant.anatomyTargetDamageMultiplier = {{"head", 1.2}, {"torso", 1.0}, {"arm", 1.0}, {"leg", 1.0}};
        combatant.anatomyTargetHitChance = {{"head", 0.15}, {"torso", 0.20}, {"arm", 1.0}, {"leg", 1.0}};
        combatant.anatomyTargetSpeedMultiplier = {{"head", 0.65}, {"torso", 0.75}, {"arm", 1.0}, {"leg", 1.0}};
        for (const auto& [id, health] : combatant.anatomyHealth) {
            (void)health;
            combatant.anatomyVitality[id] = core::anatomyVitalityFor(id);
            combatant.anatomyStrengthOutputs[id] = combatant.strength;
            combatant.anatomyDexterityOutputs[id] = combatant.dexterity;
            combatant.anatomyVisualOutputs[id] = 5.0;
            combatant.anatomyAuditoryOutputs[id] = 5.0;
            combatant.anatomySoulOutputs[id] = 5.0;
            combatant.anatomyDismembered[id] = false;
            combatant.anatomyDestroyed[id] = false;
        }
    }
    for (const auto& [elementId, affinity] : character.affinities)
        combatant.elementalResistance[elementId] = affinity.resistance;
    for (std::size_t i = 0; i < data_.realms().size(); ++i)
        if (data_.realms()[i].id == character.cultivation.realmId)
            combatant.realmRank = static_cast<int>(i);
    combatant.bloodLossByPart = character.bloodState.bloodLossByPart;
    combatant.toxinsByPart = character.bloodState.toxinsByPart;
    combatant.agingFactor = core::agingPhysicalFactor(character, core::CharacterModifierParams{});
    combatant.bloodFactorAtCreation =
        core::bloodAttributeFactor(character, core::CharacterModifierParams{});
    combatant.powerRating = combatant.maximumPhysicalHp + combatant.maximumSoulHp +
        combatant.bodyDefense * 10.0 + combatant.soulDefense * 10.0 +
        combatant.maximumPhysicalStamina * 0.5 + combatant.strength * 5.0 +
        combatant.dexterity * 5.0 + combatant.speed * 5.0;
    return combatant;
}

} // namespace terra::systems
