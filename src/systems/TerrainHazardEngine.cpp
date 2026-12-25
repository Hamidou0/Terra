#include "TerrainHazardEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

std::vector<std::string> TerrainHazardEngine::resolveTargets(
        const core::Character& character, const std::string& target) const {
    std::vector<std::string> nodes;
    if (target == "all_anatomy") {
        for (const auto& [id, node] : character.anatomy.nodes) {
            if (node.bloodNode || id == "blood") continue;
            nodes.push_back(id);
        }
    } else {
        const auto found = character.anatomy.nodes.find(target);
        if (found != character.anatomy.nodes.end() && !found->second.bloodNode &&
            target != "blood")
            nodes.push_back(target);
    }
    std::sort(nodes.begin(), nodes.end());
    return nodes;
}

double TerrainHazardEngine::qiMultiplier(
        const registry::HazardDefinition& hazard, double cellQi) const {
    const double reference = hazard.referenceQi > 0.0
        ? hazard.referenceQi : balance_.hazard.referenceQi;
    const double exponent = hazard.qiExponent;
    const double minimum = std::min(hazard.minQiMultiplier,
        hazard.maxQiMultiplier);
    const double maximum = std::max(hazard.minQiMultiplier,
        hazard.maxQiMultiplier);
    const double ratio = std::max(0.0, cellQi) / std::max(1.0e-9, reference);
    if (ratio <= 0.0) return std::max(0.0, minimum);
    const double scaled = std::pow(ratio, std::max(0.0, exponent));
    return std::clamp(scaled, std::max(0.0, minimum), std::max(0.0, maximum));
}

double TerrainHazardEngine::resistanceFor(
        const registry::MethodDefinition* activeMethod,
        const std::string& hazardId) const {
    if (activeMethod == nullptr) return 0.0;
    const auto found = activeMethod->hazardResistances.find(hazardId);
    if (found == activeMethod->hazardResistances.end()) return 0.0;
    const double cap = std::clamp(balance_.hazard.maxResistance, 0.0, 0.8);
    return std::clamp(found->second, 0.0, cap);
}

HazardExposureResult TerrainHazardEngine::applyExposure(
        core::Character& character,
        const std::vector<HazardInstance>& hazards, double cellQi, double ticks,
        const registry::MethodDefinition* activeMethod, bool traversal) const {
    const auto apply = [&](bool isTraversal, double fixedTicks,
                           double minutesInCell) {
        HazardExposureResult result;
        if (!std::isfinite(fixedTicks)) return result;
        // Deterministic hazard application order; effects within a hazard
        // follow their data order, and each hazard is mitigated independently.
        for (const auto& instance : hazards) {
            if (instance.id.empty() || instance.intensity <= 0.0) continue;
            const auto* hazard = data_.hazard(instance.id);
            if (hazard == nullptr) continue;
            if (isTraversal && !hazard->appliesOnTraversal) continue;
            if (!isTraversal && !hazard->appliesWhileStanding) continue;
            if (hazard->effects.empty()) continue;
            const double hazardTicks = isTraversal && minutesInCell >= 0.0
                ? std::max(hazard->minEntryTickFraction, minutesInCell / 10.0)
                : fixedTicks;
            if (!std::isfinite(hazardTicks) || hazardTicks <= 0.0) continue;
            const double qiScale = qiMultiplier(*hazard, cellQi);
            const double resistance = resistanceFor(activeMethod, hazard->id);
            const double mitigation = 1.0 - resistance;
            for (const auto& effect : hazard->effects) {
                if (effect.kind == "burn") {
                    const double perNode = effect.basePerTick *
                        std::max(0.0, instance.intensity) * qiScale * hazardTicks *
                        mitigation;
                    if (perNode <= 0.0) continue;
                    const auto targets = resolveTargets(character, effect.target);
                    for (const auto& nodeId : targets) {
                        if (injuryEngine_.applyEnvironmentalBurn(character,
                                hazard->id, nodeId, perNode))
                            result.criticalBurn = true;
                    }
                    result.burnDamage += perNode *
                        static_cast<double>(targets.size());
                    result.anyExposure = true;
                } else if (effect.kind == "toxin") {
                    const double perNode = effect.baseLoadPerTick *
                        std::max(0.0, instance.intensity) * qiScale * hazardTicks *
                        mitigation;
                    if (perNode <= 0.0) continue;
                    const auto targets = resolveTargets(character, effect.target);
                    for (const auto& nodeId : targets) {
                        bloodEngine_.applyToxin(character, nodeId,
                            effect.toxinType, perNode);
                    }
                    result.toxinLoad += perNode *
                        static_cast<double>(targets.size());
                    result.anyExposure = true;
                }
            }
        }
        if (result.anyExposure &&
            character.anatomy.physicalHealthFraction() <= 0.0) {
            result.lethal = true;
            result.cause = "burn";
        }
        return result;
    };
    if (traversal)
        return apply(true, -1.0, ticks * 10.0);
    return apply(false, ticks, -1.0);
}

HazardExposureResult TerrainHazardEngine::applyTraversalExposure(
        core::Character& character,
        const std::vector<HazardInstance>& hazards, double cellQi,
        double minutesInCell, const registry::MethodDefinition* activeMethod) const {
    if (!std::isfinite(minutesInCell) || minutesInCell <= 0.0)
        return HazardExposureResult{};
    HazardExposureResult result;
    // Reuse the shared exposure path with traversal-specific per-hazard tick
    // floors. applyExposure(traversal=true) expects ticks*10 as minutes, so
    // encode minutesInCell / 10 into the ticket argument.
    return applyExposure(character, hazards, cellQi, minutesInCell / 10.0,
        activeMethod, true);
}

} // namespace terra::systems
