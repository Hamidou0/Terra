#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {

constexpr double kBaselineOutput = 5.0;
constexpr double kSecondaryHealthTrainingShare = 0.20;

bool isPhysicalAttribute(const std::string& id) {
    return id == "strength" || id == "dexterity" || id == "constitution" ||
        id == "physical_stamina";
}

double nodeConditionOrOne(const core::Character& character, const std::string& nodeId) {
    const auto found = character.anatomy.nodes.find(nodeId);
    if (found == character.anatomy.nodes.end()) return 1.0;
    return std::clamp(found->second.integrity /
                          std::max(0.001, found->second.maximumIntegrity),
                      0.0, 1.0);
}

double nodeConditionOrOne(const core::Combatant& combatant, const std::string& nodeId) {
    const auto health = combatant.anatomyHealth.find(nodeId);
    if (health == combatant.anatomyHealth.end()) return 1.0;
    const auto maximum = combatant.anatomyMaximumHealth.find(nodeId);
    const double maxHealth = maximum == combatant.anatomyMaximumHealth.end()
        ? 100.0 : std::max(0.001, maximum->second);
    return std::clamp(health->second / maxHealth, 0.0, 1.0);
}

bool nodeDisabled(const core::Combatant& combatant, const std::string& nodeId) {
    const auto dismembered = combatant.anatomyDismembered.find(nodeId);
    if (dismembered != combatant.anatomyDismembered.end() && dismembered->second) return true;
    const auto destroyed = combatant.anatomyDestroyed.find(nodeId);
    return destroyed != combatant.anatomyDestroyed.end() && destroyed->second;
}

double storedAttribute(const core::Character& character, const std::string& id) {
    const auto found = character.attributes.find(id);
    return found == character.attributes.end() ? 0.0 : found->second.value;
}

// Active-method gain multipliers for a channel/part. Returns {global, part}.
std::pair<double, double> methodMultipliers(
    const core::Character& character, const registry::GameDataRegistry& data,
    const std::string& channel, const std::string& nodeId, bool soulNode = false) {
    double global = 1.0;
    double part = 1.0;
    for (const auto& method : character.cultivation.methods) {
        if (!method.activelyCultivated) continue;
        const auto* definition = data.method(method.id);
        if (definition == nullptr) continue;
        if (const auto found = definition->gainMultipliers.globalAttributes.find(channel);
            found != definition->gainMultipliers.globalAttributes.end())
            global *= std::max(0.0, found->second);
        const auto& partMap = soulNode ? definition->gainMultipliers.soulParts
                                       : definition->gainMultipliers.bodyParts;
        if (const auto found = partMap.find(nodeId); found != partMap.end())
            part *= std::max(0.0, found->second);
    }
    return {global, part};
}

std::vector<std::string> presentPhysicalNodes(const core::Character& character) {
    std::vector<std::string> ids;
    for (const auto& [id, node] : character.anatomy.nodes)
        if (!node.soulNode && !node.secondary && !node.bloodNode && node.healthPool &&
            !node.incapacitated())
            ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    return ids;
}

} // namespace

double anatomyConditionCurve(double conditionFraction) {
    return std::clamp(conditionFraction, 0.0, 1.0);
}

double partCondition(const core::AnatomyNodeState& node) {
    return std::clamp(node.integrity / std::max(0.001, node.maximumIntegrity),
                      0.0, 1.0);
}

double partStrengthOutput(const core::Character& character,
                          const core::AnatomyNodeState& node) {
    if (node.incapacitated()) return 0.0;
    if (node.strengthOutput > 0.0) return node.strengthOutput;
    return storedAttribute(character, "strength");
}

double partDexterityOutput(const core::Character& character,
                           const core::AnatomyNodeState& node) {
    if (node.incapacitated()) return 0.0;
    if (node.dexterityOutput > 0.0) return node.dexterityOutput;
    return storedAttribute(character, "dexterity");
}

void recomputePartMaxima(core::Character& character) {
    for (auto& [id, node] : character.anatomy.nodes) {
        (void)id;
        if (node.soulNode) continue;
        if (!node.healthPool) {
            node.maximumIntegrity = 0.0;
            node.integrity = 0.0;
            continue;
        }
        const bool disabled = node.incapacitated();
        const double oldMaximum = std::max(0.001, node.maximumIntegrity);
        const double condition = disabled
            ? 0.0 : std::clamp(node.integrity / oldMaximum, 0.0, 1.0);
        const double base = node.baseHealth > 0.0 ? node.baseHealth : 50.0;
        const double growth = node.healthGrowthRate >= 0.0 ? node.healthGrowthRate : 0.004;
        node.maximumIntegrity = base * (1.0 + std::max(0.0, node.healthTraining) * growth);
        node.integrity = disabled ? 0.0
            : std::clamp(node.maximumIntegrity * condition, 0.0, node.maximumIntegrity);
    }
    refreshEffectiveMaximumQi(character);
}

double presentationAttributeValue(const core::Character& character,
                                  const std::string& attributeId) {
    if (!isPhysicalAttribute(attributeId) || character.anatomy.nodes.empty())
        return -1.0;
    const double presented = character.anatomy.presentationAttribute(attributeId);
    if (presented >= 0.0) return presented;
    // Fallback for legacy/manual characters whose parts carry no outputs:
    // presentation means use the stored globals as uniform part outputs.
    if (attributeId == "constitution")
        return storedAttribute(character, "constitution");
    return storedAttribute(character, attributeId);
}

void refreshPresentationAttributes(core::Character& character) {
    for (const char* id : {"strength", "dexterity", "constitution",
                           "physical_stamina"}) {
        const double presented = presentationAttributeValue(character, id);
        if (presented < 0.0) continue;
        if (auto found = character.attributes.find(id);
            found != character.attributes.end())
            found->second.value = presented;
    }
}

bool isAnatomyProgressionChannel(const std::string& channel) {
    return channel == "visual_perception" || channel == "auditory_perception" ||
        channel == "soul_sea";
}

double effectiveVisualPerception(const core::Character& character) {
    if (character.anatomy.nodes.empty()) return kBaselineOutput;
    const auto head = character.anatomy.nodes.find("head");
    if (head == character.anatomy.nodes.end()) return kBaselineOutput;
    const double base = head->second.visualOutput > 0.0
        ? head->second.visualOutput : kBaselineOutput;
    const double gate = nodeConditionOrOne(character, "head") *
        nodeConditionOrOne(character, "eyes");
    return base * gate *
        std::clamp(character.needs.conditionAttributeMultiplier, 0.05, 1.0) *
        core::bloodAttributeFactor(character, core::CharacterModifierParams{});
}

double effectiveAuditoryPerception(const core::Character& character) {
    if (character.anatomy.nodes.empty()) return kBaselineOutput;
    const auto head = character.anatomy.nodes.find("head");
    if (head == character.anatomy.nodes.end()) return kBaselineOutput;
    const double base = head->second.auditoryOutput > 0.0
        ? head->second.auditoryOutput : kBaselineOutput;
    const double gate = nodeConditionOrOne(character, "head") *
        nodeConditionOrOne(character, "ears");
    return base * gate *
        std::clamp(character.needs.conditionAttributeMultiplier, 0.05, 1.0) *
        core::bloodAttributeFactor(character, core::CharacterModifierParams{});
}

double effectiveVisualPerception(const core::Combatant& combatant) {
    const auto head = combatant.anatomyHealth.find("head");
    if (head == combatant.anatomyHealth.end()) return kBaselineOutput;
    double output = 0.0;
    if (const auto found = combatant.anatomyVisualOutputs.find("head");
        found != combatant.anatomyVisualOutputs.end())
        output = found->second;
    if (output <= 0.0) output = kBaselineOutput;
    return output * nodeConditionOrOne(combatant, "head") *
        nodeConditionOrOne(combatant, "eyes") *
        core::bloodFactorFromPercent(combatant.bloodPercentLive(),
                                     core::CharacterModifierParams{});
}

double effectiveAuditoryPerception(const core::Combatant& combatant) {
    const auto head = combatant.anatomyHealth.find("head");
    if (head == combatant.anatomyHealth.end()) return kBaselineOutput;
    double output = 0.0;
    if (const auto found = combatant.anatomyAuditoryOutputs.find("head");
        found != combatant.anatomyAuditoryOutputs.end())
        output = found->second;
    if (output <= 0.0) output = kBaselineOutput;
    return output * nodeConditionOrOne(combatant, "head") *
        nodeConditionOrOne(combatant, "ears") *
        core::bloodFactorFromPercent(combatant.bloodPercentLive(),
                                     core::CharacterModifierParams{});
}

double effectiveSoulSeaOutput(const core::Character& character) {
    if (character.anatomy.nodes.empty()) return kBaselineOutput;
    const auto node = character.anatomy.nodes.find("soul_sea");
    if (node == character.anatomy.nodes.end()) return kBaselineOutput;
    const double base = node->second.soulOutput > 0.0
        ? node->second.soulOutput : kBaselineOutput;
    return base * nodeConditionOrOne(character, "soul_sea") *
        std::clamp(character.needs.conditionAttributeMultiplier, 0.05, 1.0) *
        core::bloodAttributeFactor(character, core::CharacterModifierParams{});
}

double effectiveSoulSeaOutput(const core::Combatant& combatant) {
    if (!combatant.anatomyHealth.contains("soul_sea")) return kBaselineOutput;
    double output = 0.0;
    if (const auto found = combatant.anatomySoulOutputs.find("soul_sea");
        found != combatant.anatomySoulOutputs.end())
        output = found->second;
    if (output <= 0.0) output = kBaselineOutput;
    return output * nodeConditionOrOne(combatant, "soul_sea") *
        core::bloodFactorFromPercent(combatant.bloodPercentLive(),
                                     core::CharacterModifierParams{});
}

namespace {
double conditionTolerance(double a, double b) {
    return 1.0e-9 * std::max(1.0, std::max(std::abs(a), std::abs(b)));
}

void syncExternalEffectiveMaximumQi(core::Character& character) {
    auto& state = character.cultivation;
    const double multiplier = meridianMultiplier(character);
    if (std::abs(state.maximumQi - state.maximumQiSyncValue) >
        conditionTolerance(state.maximumQi, state.maximumQiSyncValue)) {
        // Legacy/UI/tests sometimes assign the effective maximum directly.
        // Adopt that value as the current effective cap by deriving its base.
        state.baseMaximumQi = state.maximumQi / std::max(multiplier, 1.0e-9);
    }
    if (!std::isfinite(state.baseMaximumQi) || state.baseMaximumQi < 0.0)
        state.baseMaximumQi = 0.0;
    state.maximumQiSyncValue = state.maximumQi;
}
}

double nodeLiveCondition(const core::Character& character, const std::string& nodeId) {
    const auto found = character.anatomy.nodes.find(nodeId);
    if (found == character.anatomy.nodes.end()) return 1.0;
    const auto& node = found->second;
    if (!node.healthPool) {
        if (nodeId == "meridians") return meridianCondition(character);
        return node.incapacitated() ? 0.0 : 1.0;
    }
    if (node.incapacitated()) return 0.0;
    return std::clamp(node.integrity / std::max(0.001, node.maximumIntegrity), 0.0, 1.0);
}

double nodeLiveCondition(const core::Combatant& combatant, const std::string& nodeId) {
    const auto health = combatant.anatomyHealth.find(nodeId);
    if (health == combatant.anatomyHealth.end()) {
        if (nodeId == "meridians") return meridianCondition(combatant);
        return 1.0;
    }
    const auto maximum = combatant.anatomyMaximumHealth.find(nodeId);
    const double maxHealth = maximum == combatant.anatomyMaximumHealth.end()
        ? 100.0 : std::max(0.001, maximum->second);
    return std::clamp(health->second / maxHealth, 0.0, 1.0);
}

double meridianCondition(const core::Character& character) {
    double weighted = 0.0;
    double totalWeight = 0.0;
    for (const auto& [id, node] : character.anatomy.nodes) {
        (void)id;
        if (node.soulNode || !node.healthPool || node.meridianChannel || node.bloodNode) continue;
        const double weight = std::max(0.0, node.weight);
        const double condition = node.incapacitated() ? 0.0
            : std::clamp(node.integrity / std::max(0.001, node.maximumIntegrity), 0.0, 1.0);
        weighted += weight * condition;
        totalWeight += weight;
    }
    return totalWeight > 0.0 ? std::clamp(weighted / totalWeight, 0.0, 1.0) : 1.0;
}

double meridianCondition(const core::Combatant& combatant) {
    double weighted = 0.0;
    double totalWeight = 0.0;
    for (const auto& [id, health] : combatant.anatomyHealth) {
        const auto soul = combatant.anatomySoulNodes.find(id);
        if (soul != combatant.anatomySoulNodes.end() && soul->second) continue;
        const auto healthPool = combatant.anatomyHealthPool.find(id);
        if (healthPool != combatant.anatomyHealthPool.end() && !healthPool->second) continue;
        if (id == "meridians") continue;
        if (combatant.anatomyBloodNodes.contains(id) &&
            combatant.anatomyBloodNodes.at(id)) continue;
        const double weight = combatant.anatomyWeights.contains(id)
            ? std::max(0.0, combatant.anatomyWeights.at(id)) : 1.0;
        const double maximum = combatant.anatomyMaximumHealth.contains(id)
            ? std::max(0.001, combatant.anatomyMaximumHealth.at(id)) : 100.0;
        const double condition = std::clamp(health / maximum, 0.0, 1.0);
        weighted += weight * condition;
        totalWeight += weight;
    }
    return totalWeight > 0.0 ? std::clamp(weighted / totalWeight, 0.0, 1.0) : 1.0;
}

double meridianQuality(const core::Character& character) {
    const auto found = character.anatomy.nodes.find("meridians");
    if (found == character.anatomy.nodes.end()) return 1.0;
    return std::max(0.0, found->second.meridianQuality);
}

double meridianMultiplier(const core::Character& character) {
    if (character.anatomy.nodes.empty()) return 1.0;
    const auto found = character.anatomy.nodes.find("meridians");
    if (found == character.anatomy.nodes.end()) return 1.0;
    return std::max(0.0, meridianQuality(character) * meridianCondition(character));
}

double meridianMultiplier(const core::Combatant& combatant) {
    if (combatant.anatomyHealth.empty()) return 1.0;
    return std::max(0.0, combatant.meridianQuality * meridianCondition(combatant));
}

double resolvedBaseMaximumQi(const core::Character& character) {
    const auto& state = character.cultivation;
    const double multiplier = meridianMultiplier(character);
    if (std::abs(state.maximumQi - state.maximumQiSyncValue) >
        conditionTolerance(state.maximumQi, state.maximumQiSyncValue)) {
        return state.maximumQi / std::max(multiplier, 1.0e-9);
    }
    return std::max(0.0, state.baseMaximumQi);
}

void refreshEffectiveMaximumQi(core::Character& character, bool reconcileExternal) {
    auto& state = character.cultivation;
    const double multiplier = meridianMultiplier(character);
    if (reconcileExternal) syncExternalEffectiveMaximumQi(character);
    if (!std::isfinite(state.baseMaximumQi) || state.baseMaximumQi < 0.0)
        state.baseMaximumQi = 0.0;
    state.meridianMultiplier = multiplier;
    state.maximumQi = std::max(0.0, state.baseMaximumQi * multiplier);
    state.maximumQiSyncValue = state.maximumQi;
    state.currentQi = std::clamp(state.currentQi, 0.0, state.maximumQi);
}

void setBaseMaximumQi(core::Character& character, double base) {
    syncExternalEffectiveMaximumQi(character);
    character.cultivation.baseMaximumQi = std::isfinite(base) ? std::max(0.0, base) : 0.0;
    refreshEffectiveMaximumQi(character, false);
}

void addBaseMaximumQi(core::Character& character, double delta) {
    syncExternalEffectiveMaximumQi(character);
    const double next = character.cultivation.baseMaximumQi +
        (std::isfinite(delta) ? delta : 0.0);
    character.cultivation.baseMaximumQi = std::max(0.0, next);
    refreshEffectiveMaximumQi(character, false);
}

void setEffectiveMaximumQi(core::Character& character, double effective) {
    syncExternalEffectiveMaximumQi(character);
    const double multiplier = meridianMultiplier(character);
    const double wanted = std::isfinite(effective) ? std::max(0.0, effective) : 0.0;
    character.cultivation.baseMaximumQi = wanted / std::max(multiplier, 1.0e-9);
    refreshEffectiveMaximumQi(character, false);
}

double awardMeridianQuality(core::Character& character, double amount,
                            const registry::GameDataRegistry& data) {
    if (!std::isfinite(amount) || amount <= 0.0) return 0.0;
    const auto found = character.anatomy.nodes.find("meridians");
    if (found == character.anatomy.nodes.end()) return 0.0;
    const auto [globalMultiplier, partMultiplier] =
        methodMultipliers(character, data, "meridian_quality", "meridians");
    const double gained = amount * std::max(0.0, globalMultiplier) *
        std::max(0.0, partMultiplier);
    if (gained <= 0.0) return 0.0;
    found->second.meridianQuality += gained;
    if (found->second.baseMeridianQuality <= 0.0)
        found->second.baseMeridianQuality = 1.0;
    refreshEffectiveMaximumQi(character);
    return gained;
}

double armorCoverageWeight(const core::Combatant& target,
                           const core::CombatArmorLayer& layer,
                           const std::string& nodeId) {
    if (layer.coverage.empty()) return 1.0;
    if (const auto found = layer.coverage.find(nodeId); found != layer.coverage.end())
        return std::clamp(found->second, 0.0, 1.0);
    // Protected children inherit their parent's coverage unless explicitly
    // present in the layer map (an explicit 0 opts the child out).
    if (const auto parent = target.anatomyProtectedBy.find(nodeId);
        parent != target.anatomyProtectedBy.end() && !parent->second.empty()) {
        return armorCoverageWeight(target, layer, parent->second);
    }
    return 0.0;
}

NodeArmorStats combatantArmorForNode(const core::Combatant& target,
                                     const std::string& nodeId) {
    NodeArmorStats stats;
    if (target.armorLayers.empty()) {
        // Legacy/synthetic combatants that carry aggregate armor fields only.
        if (target.armorDurability > 0) {
            stats.physicalFlatDefense = target.armorFlatPhysicalDefense;
            stats.soulFlatDefense = target.armorFlatSoulDefense;
            stats.physicalReductionPercent = std::clamp(
                target.armorPhysicalReductionPercent, 0.0, 0.95);
            stats.soulReductionPercent = std::clamp(
                target.armorSoulReductionPercent, 0.0, 0.95);
            stats.physicalAbsorptionCap = std::max(0.0, target.armorPhysicalAbsorptionCap);
            stats.soulAbsorptionCap = std::max(0.0, target.armorSoulAbsorptionCap);
            stats.durability = target.armorDurability;
            stats.maximumDurability = target.armorMaximumDurability;
        }
        return stats;
    }
    for (const auto& layer : target.armorLayers) {
        if (layer.durability <= 0) continue;
        const double coverage = armorCoverageWeight(target, layer, nodeId);
        if (coverage <= 0.0) continue;
        stats.physicalFlatDefense += layer.physicalFlatDefense * coverage;
        stats.soulFlatDefense += layer.soulFlatDefense * coverage;
        stats.physicalReductionPercent += layer.physicalReductionPercent * coverage;
        stats.soulReductionPercent += layer.soulReductionPercent * coverage;
        stats.physicalAbsorptionCap += layer.physicalAbsorptionCap * coverage;
        stats.soulAbsorptionCap += layer.soulAbsorptionCap * coverage;
        stats.durability = std::max(stats.durability, layer.durability);
        stats.maximumDurability = std::max(stats.maximumDurability, layer.maximumDurability);
    }
    stats.physicalReductionPercent = std::clamp(stats.physicalReductionPercent, 0.0, 0.95);
    stats.soulReductionPercent = std::clamp(stats.soulReductionPercent, 0.0, 0.95);
    return stats;
}

double combatantNodePhysicalDefense(const core::Combatant& target,
                                    const std::string& nodeId) {
    const auto found = target.anatomyBodyDefense.find(nodeId);
    if (found == target.anatomyBodyDefense.end()) return std::max(0.0, target.bodyDefense);
    const double condition = nodeLiveCondition(target, nodeId);
    return std::max(0.0, found->second) * condition;
}

double combatantNodeSoulDefense(const core::Combatant& target,
                                const std::string& nodeId) {
    const auto found = target.anatomySoulDefense.find(nodeId);
    if (found == target.anatomySoulDefense.end()) return std::max(0.0, target.soulDefense);
    const double condition = nodeLiveCondition(target, nodeId);
    return std::max(0.0, found->second) * condition;
}

WeightedOutput weightedOutput(
    const core::Character& character,
    const std::unordered_map<std::string, double>& strengthWeights,
    const std::unordered_map<std::string, double>& dexterityWeights,
    const std::unordered_map<std::string, double>* soulWeights) {
    WeightedOutput out;
    if (character.anatomy.nodes.empty()) {
        // Legacy/manual characters without anatomy: stored globals stand in.
        const double fallbackFactor =
            std::clamp(character.needs.conditionAttributeMultiplier, 0.05, 1.0) *
            core::agingPhysicalFactor(character, core::CharacterModifierParams{});
        out.strength = storedAttribute(character, "strength") * fallbackFactor;
        out.dexterity = storedAttribute(character, "dexterity") * fallbackFactor;
        out.visual = kBaselineOutput;
        out.auditory = kBaselineOutput;
        out.soul = kBaselineOutput;
        return out;
    }
    for (const auto& [nodeId, weight] : strengthWeights) {
        const auto found = character.anatomy.nodes.find(nodeId);
        if (found == character.anatomy.nodes.end()) continue;
        out.strength += weight * partStrengthOutput(character, found->second) *
            anatomyConditionCurve(partCondition(found->second));
    }
    for (const auto& [nodeId, weight] : dexterityWeights) {
        const auto found = character.anatomy.nodes.find(nodeId);
        if (found == character.anatomy.nodes.end()) continue;
        out.dexterity += weight * partDexterityOutput(character, found->second) *
            anatomyConditionCurve(partCondition(found->second));
    }
    const double needsFactor =
        std::clamp(character.needs.conditionAttributeMultiplier, 0.05, 1.0);
    const double physicalFactor = needsFactor *
        core::agingPhysicalFactor(character, core::CharacterModifierParams{}) *
        core::bloodAttributeFactor(character, core::CharacterModifierParams{});
    out.strength *= physicalFactor;
    out.dexterity *= physicalFactor;
    out.visual = effectiveVisualPerception(character);
    out.auditory = effectiveAuditoryPerception(character);
    if (soulWeights != nullptr) {
        for (const auto& [nodeId, weight] : *soulWeights) {
            const auto found = character.anatomy.nodes.find(nodeId);
            if (found == character.anatomy.nodes.end() || !found->second.soulNode) continue;
            const double base = found->second.soulOutput > 0.0
                ? found->second.soulOutput : kBaselineOutput;
            // effective* perception helpers below apply needs x blood once;
            // soul output here applies the same single factor (no double needs).
            out.soul += weight * base * anatomyConditionCurve(partCondition(found->second)) *
                needsFactor *
                core::bloodAttributeFactor(character, core::CharacterModifierParams{});
        }
    }
    return out;
}

WeightedOutput weightedOutput(
    const core::Combatant& combatant,
    const std::unordered_map<std::string, double>& strengthWeights,
    const std::unordered_map<std::string, double>& dexterityWeights,
    const std::unordered_map<std::string, double>* soulWeights) {
    WeightedOutput out;
    const auto effective = [&combatant](const std::string& nodeId, bool strength) {
        const auto& outputs = strength ? combatant.anatomyStrengthOutputs
                                       : combatant.anatomyDexterityOutputs;
        double output = 0.0;
        if (const auto found = outputs.find(nodeId); found != outputs.end())
            output = found->second;
        if (output <= 0.0)
            output = strength ? combatant.strength : combatant.dexterity;
        const auto health = combatant.anatomyHealth.find(nodeId);
        const auto maximum = combatant.anatomyMaximumHealth.find(nodeId);
        if (health == combatant.anatomyHealth.end() || nodeDisabled(combatant, nodeId))
            return 0.0;
        const double maxHealth = maximum == combatant.anatomyMaximumHealth.end()
            ? 100.0 : std::max(0.001, maximum->second);
        return output * anatomyConditionCurve(
            std::clamp(health->second / maxHealth, 0.0, 1.0));
    };
    for (const auto& [nodeId, weight] : strengthWeights)
        out.strength += weight * effective(nodeId, true);
    for (const auto& [nodeId, weight] : dexterityWeights)
        out.dexterity += weight * effective(nodeId, false);
    out.visual = effectiveVisualPerception(combatant);
    out.auditory = effectiveAuditoryPerception(combatant);
    if (soulWeights != nullptr) {
        for (const auto& [nodeId, weight] : *soulWeights) {
            if (!combatant.anatomySoulNodes.contains(nodeId) ||
                !combatant.anatomySoulNodes.at(nodeId)) continue;
            const auto health = combatant.anatomyHealth.find(nodeId);
            if (health == combatant.anatomyHealth.end()) continue;
            const auto maximum = combatant.anatomyMaximumHealth.find(nodeId);
            const double maxHealth = maximum == combatant.anatomyMaximumHealth.end()
                ? 100.0 : std::max(0.001, maximum->second);
            double base = kBaselineOutput;
            if (const auto found = combatant.anatomySoulOutputs.find(nodeId);
                found != combatant.anatomySoulOutputs.end() && found->second > 0.0)
                base = found->second;
            out.soul += weight * base *
                anatomyConditionCurve(std::clamp(health->second / maxHealth, 0.0, 1.0));
        }
    }
    return out;
}

double meanCombatantOutput(const core::Combatant& combatant, bool strength) {
    const auto& outputs = strength ? combatant.anatomyStrengthOutputs
                                   : combatant.anatomyDexterityOutputs;
    if (!outputs.empty()) {
        double total = 0.0;
        int count = 0;
        for (const auto& [id, value] : outputs) {
            if (combatant.anatomySoulNodes.contains(id) &&
                combatant.anatomySoulNodes.at(id))
                continue;
            if (combatant.anatomySecondary.contains(id) &&
                combatant.anatomySecondary.at(id))
                continue;
            ++count;
            if (!nodeDisabled(combatant, id)) total += value;
        }
        if (count > 0) return total / static_cast<double>(count);
    }
    return strength ? combatant.strength : combatant.dexterity;
}

void setCombatantMeanOutput(core::Combatant& combatant, bool strength, double targetMean) {
    targetMean = std::max(0.0, targetMean);
    auto& outputs = strength ? combatant.anatomyStrengthOutputs
                             : combatant.anatomyDexterityOutputs;
    double& scalar = strength ? combatant.strength : combatant.dexterity;
    scalar = targetMean;
    if (outputs.empty()) return;
    const double currentMean = meanCombatantOutput(combatant, strength);
    if (currentMean > 1.0e-9 && targetMean > 0.0) {
        const double factor = targetMean / currentMean;
        for (auto& [nodeId, value] : outputs) {
            (void)nodeId;
            if (value > 0.0) value *= factor;
        }
        return;
    }
    // Zero/empty active outputs: seed every physical primary part.
    for (auto& [nodeId, value] : outputs) {
        const bool secondary = combatant.anatomySecondary.contains(nodeId) &&
            combatant.anatomySecondary.at(nodeId);
        const bool soul = combatant.anatomySoulNodes.contains(nodeId) &&
            combatant.anatomySoulNodes.at(nodeId);
        value = (secondary || soul) ? 0.0 : targetMean;
    }
}

void ensureCombatantMeanOutputAtLeast(core::Combatant& combatant,
                                      const core::Combatant& reference,
                                      bool strength, double ratio) {
    const double referenceMean = meanCombatantOutput(reference, strength);
    if (referenceMean <= 0.0) return;
    const double wanted = referenceMean * std::max(0.0, ratio);
    const double currentMean = meanCombatantOutput(combatant, strength);
    if (currentMean < wanted) {
        setCombatantMeanOutput(combatant, strength, wanted);
        return;
    }
    double& scalar = strength ? combatant.strength : combatant.dexterity;
    scalar = std::max(scalar, wanted);
}

double combatantPhysicalFraction(const core::Combatant& combatant) {
    double loss = 0.0;
    bool any = false;
    for (const auto& [id, health] : combatant.anatomyHealth) {
        if (combatant.anatomySoulNodes.contains(id) &&
            combatant.anatomySoulNodes.at(id))
            continue;
        if (combatant.anatomyBloodNodes.contains(id) &&
            combatant.anatomyBloodNodes.at(id))
            continue;
        any = true;
        const double maximum = combatant.anatomyMaximumHealth.contains(id)
            ? std::max(0.001, combatant.anatomyMaximumHealth.at(id)) : 100.0;
        double vitality = core::anatomyVitalityFor(id);
        if (combatant.anatomyVitality.contains(id) &&
            combatant.anatomyVitality.at(id) > 0.0)
            vitality = combatant.anatomyVitality.at(id);
        loss += std::clamp(1.0 - health / maximum, 0.0, 1.0) * vitality;
    }
    if (!any) return 1.0;
    return std::clamp(1.0 - loss, 0.0, 1.0);
}

double awardPhysicalXp(core::Character& character, const std::string& channel,
                       double xp,
                       const std::unordered_map<std::string, double>& shares,
                       const registry::GameDataRegistry& data) {
    if (xp <= 0.0 || !isPhysicalAttribute(channel)) return 0.0;
    const std::vector<std::string> present = presentPhysicalNodes(character);
    if (present.empty()) return 0.0;
    const double before = presentationAttributeValue(character, channel);

    std::unordered_map<std::string, double> normalized;
    double shareSum = 0.0;
    for (const auto& nodeId : present) {
        const auto found = shares.find(nodeId);
        const double weight = found == shares.end() ? 0.0 : std::max(0.0, found->second);
        normalized[nodeId] = weight;
        shareSum += weight;
    }
    if (shareSum <= 0.0) {
        for (const auto& nodeId : present)
            normalized[nodeId] = 1.0 / static_cast<double>(present.size());
    } else {
        for (auto& [nodeId, weight] : normalized) weight /= shareSum;
    }

    for (const auto& nodeId : present) {
        auto& node = character.anatomy.nodes[nodeId];
        const auto [globalMult, partMult] =
            methodMultipliers(character, data, channel, nodeId);
        const double gained = xp * normalized[nodeId] * globalMult * partMult;
        if (channel == "strength")
            node.strengthOutput =
                (node.strengthOutput > 0.0 ? node.strengthOutput
                                           : storedAttribute(character, "strength")) +
                gained;
        else if (channel == "dexterity")
            node.dexterityOutput =
                (node.dexterityOutput > 0.0 ? node.dexterityOutput
                                            : storedAttribute(character, "dexterity")) +
                gained;
        else
            // Constitution and physical-stamina XP both grow part max HP
            // (plan v4 channel mapping); value points use awardPhysicalValue.
            node.healthTraining += gained;
    }
    if (channel == "constitution" || channel == "physical_stamina") {
        // Secondary sensory parts are excluded from presentation/global XP
        // pools but still grow slowly: each receives a reduced share of the
        // average per-primary health-training award.
        const double averagePrimaryGain = xp / static_cast<double>(present.size());
        for (auto& [id, node] : character.anatomy.nodes) {
            if (node.soulNode || !node.healthPool || node.incapacitated() || node.bloodNode) continue;
            std::string parent = node.protectedBy;
            if (parent.empty()) {
                if (const auto* definition = data.anatomyNode(id))
                    parent = definition->protectedBy;
            }
            if (parent.empty()) continue;
            const auto [globalMult, partMult] =
                methodMultipliers(character, data, channel, id, false);
            node.healthTraining += averagePrimaryGain * kSecondaryHealthTrainingShare *
                globalMult * partMult;
        }
        recomputePartMaxima(character);
    }
    // Explicit blood shares train the blood pool's healthTraining directly
    // (blood is excluded from default splits/presentation above).
    if (const auto bloodShare = shares.find("blood");
        bloodShare != shares.end() && bloodShare->second > 0.0 &&
        channel == "constitution") {
        if (auto found = character.anatomy.nodes.find("blood");
            found != character.anatomy.nodes.end() && !found->second.incapacitated()) {
            const auto [globalMult, partMult] =
                methodMultipliers(character, data, channel, "blood");
            found->second.healthTraining += xp * std::max(0.0, bloodShare->second) *
                globalMult * partMult;
            recomputePartMaxima(character);
        }
    }
    // Explicit body XP shares may include Meridian; training through the
    // existing share/method pipeline deepens the channel quality.
    if (const auto meridianShare = shares.find("meridians");
        meridianShare != shares.end() && meridianShare->second > 0.0) {
        awardMeridianQuality(character, xp * std::max(0.0, meridianShare->second) * 0.01, data);
    }
    refreshPresentationAttributes(character);
    const double after = presentationAttributeValue(character, channel);
    return std::max(0.0, after - std::max(0.0, before));
}

void awardPhysicalValue(core::Character& character, const std::string& channel,
                        double points,
                        const std::unordered_map<std::string, double>& shares,
                        const registry::GameDataRegistry& data) {
    if (points == 0.0 || !isPhysicalAttribute(channel)) return;
    if (channel == "constitution") {
        // +1 constitution point == +25 health training per part (even split
        // of the health pool growth; presentation constitution rises by the
        // points gained after the split normalization in awardPhysicalXp).
        awardPhysicalXp(character, "constitution", points * 25.0 *
                               static_cast<double>(presentPhysicalNodes(character).size()),
                       shares, data);
        return;
    }
    if (channel == "physical_stamina") {
        // Value points feed outputs directly (not health training, which
        // would double-count alongside constitution breakthrough gains):
        // every present part gains `points` on both outputs (method
        // multipliers applied), raising presentation stamina by ~points.
        (void)shares;
        for (const auto& nodeId : presentPhysicalNodes(character)) {
            auto& node = character.anatomy.nodes[nodeId];
            const auto [globalMult, partMult] =
                methodMultipliers(character, data, channel, nodeId);
            const double gained = points * globalMult * partMult;
            node.strengthOutput =
                (node.strengthOutput > 0.0 ? node.strengthOutput
                                           : storedAttribute(character, "strength")) +
                gained;
            node.dexterityOutput =
                (node.dexterityOutput > 0.0 ? node.dexterityOutput
                                            : storedAttribute(character, "dexterity")) +
                gained;
        }
        refreshPresentationAttributes(character);
        return;
    }
    awardPhysicalXp(character, channel, points, shares, data);
}

double awardAnatomyChannelXp(core::Character& character, const std::string& channel,
                             double xp, const registry::GameDataRegistry& data) {
    if (xp <= 0.0 || !isAnatomyProgressionChannel(channel)) return 0.0;
    std::string nodeId;
    if (channel == "visual_perception" || channel == "auditory_perception") {
        nodeId = "head";
    } else {
        nodeId = "soul_sea";
    }
    auto found = character.anatomy.nodes.find(nodeId);
    if (found == character.anatomy.nodes.end()) return 0.0;
    auto& node = found->second;
    const bool soulNode = node.soulNode;
    const auto [globalMult, partMult] =
        methodMultipliers(character, data, channel, nodeId, soulNode);
    const double gained = xp * globalMult * partMult;
    if (channel == "visual_perception") {
        node.visualOutput = (node.visualOutput > 0.0 ? node.visualOutput : kBaselineOutput) +
            gained;
    } else if (channel == "auditory_perception") {
        node.auditoryOutput = (node.auditoryOutput > 0.0 ? node.auditoryOutput : kBaselineOutput) +
            gained;
    } else {
        node.soulOutput = (node.soulOutput > 0.0 ? node.soulOutput : kBaselineOutput) + gained;
    }
    return gained;
}

std::unordered_map<std::string, double> lockpickDexterityWeights() {
    return {{"right_arm", 0.80}, {"left_arm", 0.15}, {"torso", 0.03},
            {"left_leg", 0.01}, {"right_leg", 0.01}};
}

std::unordered_map<std::string, double> carryStrengthWeights() {
    return {{"torso", 0.40}, {"left_arm", 0.15}, {"right_arm", 0.15},
            {"left_leg", 0.15}, {"right_leg", 0.15}};
}

std::unordered_map<std::string, double> stealthDexterityWeights() {
    return {{"left_leg", 0.35}, {"right_leg", 0.35}, {"left_arm", 0.10},
            {"right_arm", 0.10}, {"torso", 0.10}};
}

} // namespace terra::systems
