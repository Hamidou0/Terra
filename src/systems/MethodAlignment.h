#pragma once

#include "config/BalanceConfig.h"
#include "registry/Definitions.h"
#include "registry/GameDataRegistry.h"
#include "systems/CellEnvironment.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <unordered_map>

namespace terra::systems {

struct ElementAlignmentBreakdown {
    double preferredLean{0.0};
    double preferredMax{0.0};
    double opposedLean{0.0};
    double saturation{1.0};
    double alignment{1.0};
    bool hasPreferred{false};
};

inline std::set<std::string> methodPreferredElementIds(
        const registry::MethodDefinition& method,
        const registry::GameDataRegistry& data) {
    std::set<std::string> preferred;
    for (const auto& id : method.requirements.elements) preferred.insert(id);
    for (const auto& id : method.preferredElements) preferred.insert(id);
    for (const auto& id : method.preferredTags)
        if (data.element(id) != nullptr) preferred.insert(id);
    for (const auto& id : method.tags)
        if (data.element(id) != nullptr) preferred.insert(id);
    return preferred;
}

inline std::set<std::string> methodOpposedElementIds(
        const registry::MethodDefinition& method,
        const registry::GameDataRegistry& data) {
    const auto preferred = methodPreferredElementIds(method, data);
    std::set<std::string> opposed;
    for (const auto& id : method.opposedElements)
        if (!preferred.contains(id)) opposed.insert(id);
    for (const auto& id : method.opposedTags)
        if (data.element(id) != nullptr && !preferred.contains(id))
            opposed.insert(id);
    return opposed;
}

// Unified element alignment formula (plan §3.2). Preferred IDs are deduped
// across requirements, compatibility lists, preferred tags, and tags, so an
// element present in several places counts once. Saturation is based on the
// strongest preferred element weight, not on summed lean.
// Active-hazard affinity (plan 3.3): only hazards present on the current
// cell participate; choose the single multiplier with the largest absolute
// deviation from 1.0, ties broken by lowest hazard id so hazard list order
// never affects the result. Returns 1.0 for no active matching hazards.
inline double activeHazardAffinityMultiplier(
        const registry::MethodDefinition& method,
        const std::vector<HazardInstance>& hazards) {
    std::string chosenHazard;
    double chosenDeviation = 0.0;
    double chosenMultiplier = 1.0;
    for (const auto& hazard : hazards) {
        if (hazard.intensity <= 0.0) continue;
        const auto found = method.hazardPenalties.find(hazard.id);
        if (found == method.hazardPenalties.end()) continue;
        const double deviation = std::abs(found->second - 1.0);
        if (deviation <= 0.0) continue;
        if (chosenHazard.empty() || deviation > chosenDeviation + 1.0e-12 ||
            (std::abs(deviation - chosenDeviation) <= 1.0e-12 &&
             hazard.id < chosenHazard)) {
            chosenHazard = hazard.id;
            chosenDeviation = deviation;
            chosenMultiplier = found->second;
        }
    }
    return chosenMultiplier;
}

inline ElementAlignmentBreakdown computeElementAlignment(
        const registry::MethodDefinition& method,
        const registry::GameDataRegistry& data,
        const std::unordered_map<std::string, double>& weights,
        const config::BalanceConfig& balance) {
    const auto preferred = methodPreferredElementIds(method, data);
    const auto opposed = methodOpposedElementIds(method, data);
    const auto weightOf = [&weights](const std::string& id) {
        const auto found = weights.find(id);
        return found != weights.end() ? std::max(0.0, found->second) : 0.0;
    };
    double preferredSum = 0.0;
    double preferredMax = 0.0;
    for (const auto& id : preferred) {
        const double weight = weightOf(id);
        preferredSum += weight;
        preferredMax = std::max(preferredMax, weight);
    }
    double opposedSum = 0.0;
    for (const auto& id : opposed) opposedSum += weightOf(id);

    ElementAlignmentBreakdown result;
    result.hasPreferred = !preferred.empty();
    result.preferredLean = std::clamp(preferredSum, 0.0, 1.0);
    result.preferredMax = preferredMax;
    result.opposedLean = std::clamp(opposedSum, 0.0, 1.0);
    result.saturation = result.hasPreferred
        ? std::clamp(preferredMax / std::max(1.0e-9,
              balance.cultivation.preferredMatchReference), 0.0, 1.0)
        : 1.0;
    double alignment = 1.0;
    alignment += balance.cultivation.ambientElementalBonusPerLean *
        method.elementSensitivity * method.qiSensitivity * result.preferredLean;
    if (result.hasPreferred)
        alignment -= balance.cultivation.preferredMismatchPenalty *
            method.qiSensitivity * (1.0 - result.saturation);
    alignment -= balance.cultivation.opposedPenaltyPerLean *
        method.elementSensitivity * method.qiSensitivity * result.opposedLean;
    result.alignment = std::clamp(alignment, 0.30, 2.50);
    return result;
}

} // namespace terra::systems
