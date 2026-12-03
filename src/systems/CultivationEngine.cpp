#include "CultivationEngine.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace terra::systems {
namespace {
std::mt19937& rng() {
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}
double attribute(const terra::core::Character& character, const std::string& id, double fallback = 5.0) {
    const auto found = character.attributes.find(id);
    return found == character.attributes.end() ? fallback : found->second.value;
}

double activeMethodMultiplier(const terra::core::CultivationState& state, const std::string& attributeId) {
    double result = 1.0;
    for (const auto& method : state.methods) {
        if (!method.activelyCultivated) continue;
        const auto found = method.attributeGrowthMultipliers.find(attributeId);
        if (found != method.attributeGrowthMultipliers.end()) result *= found->second;
        if (attributeId == "qi_capacity") result *= method.qiCapacityMultiplier;
        if (attributeId == "qi_recovery") result *= method.qiRecoveryMultiplier;
    }
    return result;
}
}

terra::core::CultivationResult CultivationEngine::meditate(terra::core::Character& character,
                                                            terra::core::CultivationState& state,
                                                            double hours, double ambientQiDensity) {
    terra::core::CultivationResult result;
    if (!std::isfinite(hours) || hours <= 0.0 || !std::isfinite(ambientQiDensity) || ambientQiDensity < 0.0) {
        result.message = "Meditation requires positive time and non-negative ambient Qi.";
        return result;
    }
    const double root = character.spiritualRoot.currentValue;
    const double essence = attribute(character, "spiritual_essence");
    const double qiControl = attribute(character, "qi_control");
    const double rootMultiplier = std::max(0.05, 0.5 + root / 10.0);
    const double controlMultiplier = std::max(0.05, 0.5 + qiControl / 10.0);
    const double methodMultiplier = activeMethodMultiplier(state, "qi_capacity");
    const double qiPotential = hours * (0.001 + ambientQiDensity * 0.01) * rootMultiplier * controlMultiplier * methodMultiplier;
    const double capacityRoom = std::max(0.0, state.maximumQi - state.currentQi);
    result.qiGained = std::min(capacityRoom, qiPotential);
    state.currentQi += result.qiGained;
    const double dailyProgress = hours / 24.0 * 0.0001 * (1.0 + std::max(0.0, essence) / 10.0);
    state.qiExperience += dailyProgress;
    result.maximumQiGained = dailyProgress * activeMethodMultiplier(state, "maximum_qi");
    state.maximumQi += result.maximumQiGained;
    state.currentQi = std::min(state.currentQi, state.maximumQi);
    result.success = true;
    result.message = "Meditation completed; current Qi and cultivation capacity advanced.";
    return result;
}

terra::core::CultivationResult CultivationEngine::attemptBreakthrough(terra::core::Character& character,
                                                                      terra::core::CultivationState& state,
                                                                      double requiredQi,
                                                                      double baseSuccessChance) {
    terra::core::CultivationResult result;
    if (requiredQi <= 0.0 || baseSuccessChance < 0.0 || baseSuccessChance > 1.0) {
        result.message = "Invalid breakthrough requirements.";
        return result;
    }
    if (state.currentQi < requiredQi) {
        result.message = "Not enough current Qi to attempt this breakthrough.";
        return result;
    }
    const double insight = attribute(character, "insight");
    const double root = character.spiritualRoot.currentValue;
    const double method = activeMethodMultiplier(state, "breakthrough");
    const double chance = std::clamp(baseSuccessChance * (0.75 + insight / 20.0) *
                                     (0.75 + root / 20.0) * method, 0.01, 0.99);
    state.currentQi -= requiredQi;
    std::bernoulli_distribution roll(chance);
    if (roll(rng())) {
        ++state.realmStage;
        state.maximumQi *= 1.25;
        state.currentQi = std::min(state.maximumQi, state.currentQi + state.maximumQi * 0.1);
        result.success = true;
        result.maximumQiGained = state.maximumQi * 0.25;
        result.message = "Breakthrough succeeded.";
    } else {
        state.maximumQi = std::max(1.0, state.maximumQi - requiredQi * 0.05);
        state.currentQi = std::min(state.currentQi, state.maximumQi);
        result.message = "Breakthrough failed; maximum Qi was damaged.";
    }
    return result;
}

double CultivationEngine::trainAttribute(terra::core::Character& character, const std::string& attributeId,
                                         double experience, double gradeGrowthMultiplier) {
    const auto found = character.attributes.find(attributeId);
    if (found == character.attributes.end() || experience <= 0.0 || gradeGrowthMultiplier <= 0.0) return 0.0;
    auto& state = found->second;
    const double previousValue = state.value;
    state.experience += experience * gradeGrowthMultiplier;
    // Increasingly expensive levels: the next point requires more XP than the previous one.
    while (state.experience >= (state.value + 1.0) * 10.0) {
        state.experience -= (state.value + 1.0) * 10.0;
        state.value += 1.0;
    }
    return state.value - previousValue;
}

} // namespace terra::systems
