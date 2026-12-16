#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {

bool isPhysicalAttribute(const std::string& id) {
    return id == "strength" || id == "dexterity" || id == "constitution" ||
        id == "physical_stamina";
}

double storedAttribute(const core::Character& character, const std::string& id) {
    const auto found = character.attributes.find(id);
    return found == character.attributes.end() ? 0.0 : found->second.value;
}

// Active-method gain multipliers for a channel/part. Returns {global, part}.
std::pair<double, double> methodMultipliers(
    const core::Character& character, const registry::GameDataRegistry& data,
    const std::string& channel, const std::string& nodeId) {
    double global = 1.0;
    double part = 1.0;
    for (const auto& method : character.cultivation.methods) {
        if (!method.activelyCultivated) continue;
        const auto* definition = data.method(method.id);
        if (definition == nullptr) continue;
        if (const auto found = definition->gainMultipliers.globalAttributes.find(channel);
            found != definition->gainMultipliers.globalAttributes.end())
            global *= std::max(0.0, found->second);
        if (const auto found = definition->gainMultipliers.bodyParts.find(nodeId);
            found != definition->gainMultipliers.bodyParts.end())
            part *= std::max(0.0, found->second);
    }
    return {global, part};
}

std::vector<std::string> presentPhysicalNodes(const core::Character& character) {
    std::vector<std::string> ids;
    for (const auto& [id, node] : character.anatomy.nodes)
        if (!node.soulNode && !node.dismembered) ids.push_back(id);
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
    if (node.dismembered) return 0.0;
    if (node.strengthOutput > 0.0) return node.strengthOutput;
    return storedAttribute(character, "strength");
}

double partDexterityOutput(const core::Character& character,
                           const core::AnatomyNodeState& node) {
    if (node.dismembered) return 0.0;
    if (node.dexterityOutput > 0.0) return node.dexterityOutput;
    return storedAttribute(character, "dexterity");
}

void recomputePartMaxima(core::Character& character) {
    for (auto& [id, node] : character.anatomy.nodes) {
        (void)id;
        if (node.soulNode) continue;
        const double oldMaximum = std::max(0.001, node.maximumIntegrity);
        const double condition = std::clamp(node.integrity / oldMaximum, 0.0, 1.0);
        node.maximumIntegrity = 50.0 * (1.0 + std::max(0.0, node.healthTraining) * 0.004);
        node.integrity = std::clamp(node.maximumIntegrity * condition, 0.0,
                                    node.maximumIntegrity);
        node.dismembered = node.integrity <= 0.0;
    }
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

WeightedOutput weightedOutput(
    const core::Character& character,
    const std::unordered_map<std::string, double>& strengthWeights,
    const std::unordered_map<std::string, double>& dexterityWeights) {
    WeightedOutput out;
    if (character.anatomy.nodes.empty()) {
        // Legacy/manual characters without anatomy: stored globals stand in.
        out.strength = storedAttribute(character, "strength");
        out.dexterity = storedAttribute(character, "dexterity");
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
    out.strength *= needsFactor;
    out.dexterity *= needsFactor;
    return out;
}

WeightedOutput weightedOutput(
    const core::Combatant& combatant,
    const std::unordered_map<std::string, double>& strengthWeights,
    const std::unordered_map<std::string, double>& dexterityWeights) {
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
        if (health == combatant.anatomyHealth.end()) return 0.0;
        const double maxHealth = maximum == combatant.anatomyMaximumHealth.end()
            ? 100.0 : std::max(0.001, maximum->second);
        return output * anatomyConditionCurve(
            std::clamp(health->second / maxHealth, 0.0, 1.0));
    };
    for (const auto& [nodeId, weight] : strengthWeights)
        out.strength += weight * effective(nodeId, true);
    for (const auto& [nodeId, weight] : dexterityWeights)
        out.dexterity += weight * effective(nodeId, false);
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
            if (!(combatant.anatomyDismembered.contains(id) &&
                  combatant.anatomyDismembered.at(id)))
                total += value;
            ++count;
        }
        if (count > 0) return total / static_cast<double>(count);
    }
    return strength ? combatant.strength : combatant.dexterity;
}

double combatantPhysicalFraction(const core::Combatant& combatant) {
    double loss = 0.0;
    bool any = false;
    for (const auto& [id, health] : combatant.anatomyHealth) {
        if (combatant.anatomySoulNodes.contains(id) &&
            combatant.anatomySoulNodes.at(id))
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
    if (channel == "constitution" || channel == "physical_stamina")
        recomputePartMaxima(character);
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
