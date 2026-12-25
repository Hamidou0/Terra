#pragma once

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

namespace terra::systems {

// One active hazard on a generated cell. Cell hazards are runtime-generated
// from seeded terrain clusters/biome pools; they are not persisted.
struct HazardInstance {
    std::string id;
    double intensity{1.0};
};

// Shared independent environmental inputs for world, wilderness, and local
// cells: Qi amount is monotonically beneficial, element weights drive method
// alignment, and hazard instances drive exposure/affinity.
struct CellEnvironment {
    double qi{0.2};
    std::unordered_map<std::string, double> elements;
    std::vector<HazardInstance> hazards;
};

inline double hazardIntensityOn(const std::vector<HazardInstance>& hazards,
                                const std::string& hazardId) {
    for (const auto& hazard : hazards)
        if (hazard.id == hazardId) return hazard.intensity;
    return 0.0;
}

inline double totalHazardIntensity(const std::vector<HazardInstance>& hazards) {
    double total = 0.0;
    for (const auto& hazard : hazards) total += std::max(0.0, hazard.intensity);
    return total;
}

inline const HazardInstance* primaryHazardInstance(
        const std::vector<HazardInstance>& hazards) {
    const HazardInstance* best = nullptr;
    for (const auto& hazard : hazards) {
        if (hazard.intensity <= 0.0) continue;
        if (best == nullptr || hazard.id < best->id) best = &hazard;
    }
    return best;
}

inline std::string primaryHazardId(const std::vector<HazardInstance>& hazards) {
    const auto* primary = primaryHazardInstance(hazards);
    return primary != nullptr ? primary->id : std::string{};
}

// UI-only display helper: strongest element weight, tie broken by id.
inline std::string dominantElement(
        const std::unordered_map<std::string, double>& elements) {
    std::string best;
    double bestWeight = 0.0;
    for (const auto& [id, weight] : elements) {
        if (weight > bestWeight || (weight == bestWeight && !id.empty() &&
                                    (best.empty() || id < best))) {
            best = id;
            bestWeight = weight;
        }
    }
    return best;
}

} // namespace terra::systems
