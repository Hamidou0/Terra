#include "AffinityProgressionEngine.h"

#include "systems/CultivationEngine.h"

#include <algorithm>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace terra::systems {
namespace {
std::string fixed(double value, int precision = 2) {
    std::ostringstream stream;
    stream.setf(std::ios::fixed);
    stream.precision(precision);
    stream << value;
    return stream.str();
}
} // namespace

AffinityProgressionEngine::AffinityProgressionEngine(const registry::GameDataRegistry& data,
                                                     const config::BalanceConfig& balance)
    : data_(data), balance_(balance) {}

double AffinityProgressionEngine::gradeGrowthMultiplier(const core::AffinityState& affinity) const {
    const auto* grade = data_.grade(affinity.grade);
    return grade ? std::max(0.0, grade->growthMultiplier) : 1.0;
}

double AffinityProgressionEngine::rootSpecializationFactor(const core::Character& character,
                                                           const std::string& elementId) const {
    const auto& root = character.spiritualRoot;
    const std::size_t count = root.elementalLeanings.size();
    if (root.neutral || count == 0) return balance_.affinity.rootSpecializationNeutral;
    const bool leaning = std::find(root.elementalLeanings.begin(), root.elementalLeanings.end(),
        elementId) != root.elementalLeanings.end();
    if (!leaning) return 1.0;
    if (count == 1) return balance_.affinity.rootSpecializationOne;
    if (count == 2) return balance_.affinity.rootSpecializationTwo;
    return balance_.affinity.rootSpecializationThree;
}

double AffinityProgressionEngine::learningFactor(const core::Character& character,
                                                 const core::AffinityState& affinity,
                                                 const std::string& elementId) const {
    double factor = std::max(0.0, affinity.learningSpeed);
    if (factor <= 0.0) factor = gradeGrowthMultiplier(affinity);
    factor *= learningInsightFactor(balance_, character);
    const double comprehension = std::clamp(affinity.comprehension, 0.0,
        std::max(0.1, balance_.affinity.secondaryMaximum));
    factor *= 0.5 + 0.5 * comprehension;
    factor *= rootSpecializationFactor(character, elementId);
    for (const auto& method : character.cultivation.methods) {
        if (!method.activelyCultivated) continue;
        factor *= std::max(0.0, method.affinityTrainingMultiplier) *
            cultivationMethodFactor(balance_, method);
        break;
    }
    return std::max(0.0, factor);
}

double AffinityProgressionEngine::effectiveValue(const core::Character& character,
                                                 const core::AffinityState& affinity) const {
    bool suppressed = false;
    for (const auto& injury : character.injuries)
        if (injury.severity != core::InjurySeverity::Minor &&
            injury.healingHoursRemaining > 0.0)
            suppressed = true;
    return std::max(0.0, affinity.currentValue) *
        (suppressed ? balance_.affinity.injurySuppressionFactor : 1.0);
}

AffinityGain AffinityProgressionEngine::awardEnvironment(core::Character& character,
                                                         const std::string& elementId,
                                                         double hours) {
    if (!std::isfinite(hours) || hours <= 0.0) return {};
    return apply(character, elementId,
        balance_.affinity.xpPerEnvironmentHour * hours, "Environment");
}

double AffinityProgressionEngine::awardResistance(core::Character& character,
                                                  const std::string& elementId, double hits) {
    const auto found = character.affinities.find(elementId);
    if (found == character.affinities.end() || hits <= 0.0) return 0.0;
    found->second.resistance = std::min(balance_.affinity.secondaryMaximum,
        found->second.resistance + balance_.affinity.resistanceGrowthPerHit * hits);
    return found->second.resistance;
}

double AffinityProgressionEngine::maximumValue(const core::AffinityState& affinity) const {
    const auto* grade = data_.grade(affinity.grade);
    const double ceiling = grade ? std::max(0.1, grade->maximumMultiplier) : 1.0;
    return std::max(0.0, balance_.affinity.valueMaximum * ceiling);
}

double AffinityProgressionEngine::experienceToNextValue(const core::AffinityState& affinity) const {
    if (affinity.currentValue >= maximumValue(affinity)) return 0.0;
    return std::max(0.0, balance_.affinity.xpBasePerLevel +
        affinity.currentValue * balance_.affinity.xpValueScale);
}

AffinityGain AffinityProgressionEngine::estimateStudy(const core::Character& character,
                                                      const std::string& elementId,
                                                      double hours) const {
    AffinityGain result;
    if (!std::isfinite(hours) || hours <= 0.0) {
        result.message = "Choose a positive study duration.";
        return result;
    }
    const auto found = character.affinities.find(elementId);
    if (found == character.affinities.end()) {
        result.message = "The character has no affinity for " + elementId + ".";
        return result;
    }
    const auto* element = data_.element(elementId);
    result.elementId = elementId;
    result.elementName = element ? element->name : elementId;
    result.previousValue = found->second.currentValue;
    result.value = found->second.currentValue;
    result.maximumValue = maximumValue(found->second);
    result.experienceApplied = balance_.affinity.xpPerStudyHour * hours *
        learningFactor(character, found->second, elementId);
    double experience = found->second.experience + result.experienceApplied;
    while (result.value < result.maximumValue) {
        const double threshold = balance_.affinity.xpBasePerLevel +
            result.value * balance_.affinity.xpValueScale;
        if (threshold <= 0.0 || experience < threshold) break;
        experience -= threshold;
        result.value += 1.0;
        result.valueGained += 1.0;
    }
    result.success = true;
    result.message = result.elementName + " study projects +" + fixed(result.experienceApplied) +
        " XP";
    if (result.valueGained > 0.0)
        result.message += " and +" + fixed(result.valueGained, 0) + " affinity";
    result.message += ".";
    return result;
}

AffinityGain AffinityProgressionEngine::study(core::Character& character,
                                              const std::string& elementId, double hours) {
    if (!std::isfinite(hours) || hours <= 0.0) {
        AffinityGain result;
        result.message = "Choose a positive study duration.";
        return result;
    }
    return apply(character, elementId,
        balance_.affinity.xpPerStudyHour * hours, "Study");
}

AffinityGain AffinityProgressionEngine::awardCombatUse(
    core::Character& character, const registry::TechniqueDefinition& technique) {
    if (technique.elementId.empty()) {
        AffinityGain result;
        result.message.clear();
        return result;
    }
    return apply(character, technique.elementId, balance_.affinity.xpPerCombatUse,
        "Combat use");
}

AffinityGain AffinityProgressionEngine::apply(core::Character& character,
                                              const std::string& elementId,
                                              double rawExperience,
                                              const std::string& source) {
    AffinityGain result;
    const auto found = character.affinities.find(elementId);
    if (found == character.affinities.end()) {
        result.message = "The character has no affinity for " + elementId + ".";
        return result;
    }
    auto& affinity = found->second;
    const auto* element = data_.element(elementId);
    result.elementId = elementId;
    result.elementName = element ? element->name : elementId;
    result.previousValue = affinity.currentValue;
    result.maximumValue = maximumValue(affinity);
    result.experienceApplied = std::max(0.0, rawExperience) *
        learningFactor(character, affinity, elementId);
    affinity.experience += result.experienceApplied;
    character.affinityCreationXp[elementId] += result.experienceApplied;

    while (affinity.currentValue < result.maximumValue) {
        const double threshold = balance_.affinity.xpBasePerLevel +
            affinity.currentValue * balance_.affinity.xpValueScale;
        if (threshold <= 0.0 || affinity.experience < threshold) break;
        affinity.experience -= threshold;
        affinity.currentValue += 1.0;
        result.valueGained += 1.0;
    }
    const double secondaryCap = std::max(0.1, balance_.affinity.secondaryMaximum);
    affinity.learningSpeed = std::min(secondaryCap, affinity.learningSpeed +
        balance_.affinity.learningSpeedGrowthPerXp * result.experienceApplied);
    affinity.comprehension = std::min(secondaryCap, affinity.comprehension +
        balance_.affinity.comprehensionGrowthPerXp * (1.0 + result.valueGained));
    // Keep the bar bounded at the ceiling instead of accumulating unusable XP.
    if (affinity.currentValue >= result.maximumValue) {
        affinity.currentValue = result.maximumValue;
        affinity.experience = 0.0;
    }
    result.value = affinity.currentValue;
    result.success = true;
    result.message = source + " " + result.elementName + " affinity +" +
        fixed(result.experienceApplied) + " XP";
    if (result.valueGained > 0.0)
        result.message += "; value " + fixed(result.value, 1) + " (+" +
            fixed(result.valueGained, 0) + ")";
    result.message += ".";
    return result;
}

} // namespace terra::systems
