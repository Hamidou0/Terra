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
    const double value = terra::core::effectiveAttributeValue(character, id);
    return value == 0.0 ? fallback : value;
}

double activeMethodMultiplier(const terra::core::CultivationState& state, const std::string& attributeId) {
    double result = 1.0;
    for (const auto& method : state.methods) {
        if (!method.activelyCultivated) continue;
        const auto found = method.attributeGrowthMultipliers.find(attributeId);
        if (found != method.attributeGrowthMultipliers.end()) result *= found->second;
        if (attributeId == "qi_capacity") result *= method.qiCapacityMultiplier;
        if (attributeId == "qi_recovery") result *= method.qiRecoveryMultiplier;
        break;
    }
    return result;
}
}

bool CultivationEngine::switchActiveMethod(terra::core::Character& character, const std::string& methodId) {
    auto& methods = character.cultivation.methods;
    const auto target = std::find_if(methods.begin(), methods.end(), [&methodId](const auto& method) {
        return method.id == methodId;
    });
    if (!methodId.empty() && target == methods.end()) return false;
    const auto active = std::find_if(methods.begin(), methods.end(), [](const auto& method) {
        return method.activelyCultivated;
    });
    if (active != methods.end() && active->id == methodId) return true;
    if (active != methods.end()) character.cultivationMethodAttributeValues.erase(active->id);
    for (auto& method : methods) method.activelyCultivated = !methodId.empty() && method.id == methodId;
    return true;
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
    const double rootMultiplier = std::max(0.05,
        balance_.cultivation.meditationRootBaseline + root / balance_.cultivation.meditationRootDivisor);
    const double controlMultiplier = std::max(0.05,
        balance_.cultivation.meditationControlBaseline + qiControl / balance_.cultivation.meditationControlDivisor);
    const double methodMultiplier = activeMethodMultiplier(state, "qi_capacity");
    const double qiPotential = hours *
        (balance_.cultivation.meditationBaseRate + ambientQiDensity * balance_.cultivation.meditationAmbientScale) *
        rootMultiplier * controlMultiplier * methodMultiplier;
    const double capacityRoom = std::max(0.0, state.maximumQi - state.currentQi);
    result.qiGained = std::min(capacityRoom, qiPotential);
    state.currentQi += result.qiGained;
    const double dailyProgress = hours / 24.0 * balance_.cultivation.passiveQiExperiencePerDay *
        (balance_.cultivation.passiveEssenceBaseline + std::max(0.0, essence) / balance_.cultivation.passiveEssenceDivisor);
    state.qiExperience += dailyProgress;
    result.maximumQiGained = dailyProgress * activeMethodMultiplier(state, "maximum_qi");
    state.maximumQi += result.maximumQiGained;
    state.qiRecoveryPerDay = calculateQiRecoveryPerDay(character);
    state.currentQi = std::min(state.currentQi, state.maximumQi);
    result.success = true;
    result.message = "Meditation completed; current Qi and cultivation capacity advanced.";
    return result;
}

double CultivationEngine::calculateQiRecoveryPerDay(const terra::core::Character& character) const {
    const double root = std::max(0.0, character.spiritualRoot.currentValue);
    const double qiControl = std::max(0.0, attribute(character, "qi_control"));
    const auto* grade = data_.grade(character.spiritualRoot.grade);
    const double gradePotential = grade ? grade->growthMultiplier : 1.0;
    const double rootPotential = gradePotential *
        (balance_.cultivation.qiRecoveryRootBase + root * balance_.cultivation.qiRecoveryRootValueScale);
    const double control = balance_.cultivation.qiRecoveryControlBaseline +
        qiControl / std::max(0.001, balance_.cultivation.qiRecoveryControlDivisor);
    return rootPotential * control * activeMethodMultiplier(character.cultivation, "qi_recovery") *
        std::max(0.0, 1.0 + character.anatomy.effect("qiRecovery", false));
}

double CultivationEngine::restoreQi(terra::core::Character& character, double elapsedHours, bool inCombat) {
    if (!std::isfinite(elapsedHours) || elapsedHours <= 0.0) return 0.0;
    auto& cultivation = character.cultivation;
    cultivation.qiRecoveryPerDay = calculateQiRecoveryPerDay(character);
    const double multiplier = inCombat ? balance_.cultivation.combatRecoveryFactor : 1.0;
    const double amount = cultivation.qiRecoveryPerDay * (elapsedHours / 24.0) * multiplier;
    const double before = cultivation.currentQi;
    cultivation.currentQi = std::clamp(before + amount, 0.0, cultivation.maximumQi);
    return cultivation.currentQi - before;
}

terra::core::CultivationResult CultivationEngine::attemptBreakthrough(terra::core::Character& character,
                                                                      terra::core::CultivationState& state) {
    terra::core::CultivationResult result;
    std::string destinationRealmId;
    int destinationStageIndex = 0;
    const auto* destination = nextStage(state, &destinationRealmId, &destinationStageIndex);
    if (!destination) {
        result.message = "You have reached the final configured cultivation stage.";
        return result;
    }
    if (destination->requiresSpiritualRoot && character.spiritualRoot.currentValue <= 0.0) {
        result.message = "This realm requires a Spiritual Root.";
        return result;
    }
    if (state.currentQi < destination->breakthroughQiCost) {
        result.message = "Not enough current Qi to attempt this breakthrough.";
        return result;
    }
    const double insight = attribute(character, "insight");
    const double root = character.spiritualRoot.currentValue;
    const double method = activeMethodMultiplier(state, "breakthrough");
    const double chance = std::clamp(destination->baseSuccessChance *
        (balance_.cultivation.breakthroughInsightBaseline +
         insight / balance_.cultivation.breakthroughInsightDivisor) *
        (balance_.cultivation.breakthroughRootBaseline +
         root / balance_.cultivation.breakthroughRootDivisor) * method,
        balance_.cultivation.breakthroughMinimumChance,
        balance_.cultivation.breakthroughMaximumChance);
    state.currentQi -= destination->breakthroughQiCost;
    std::bernoulli_distribution roll(chance);
    if (roll(rng())) {
        const std::string previousRealmId = state.realmId;
        const double oldMaximumQi = state.maximumQi;
        state.realmId = destinationRealmId;
        state.realmStage = destinationStageIndex;
        state.maximumQi = std::max(state.maximumQi, destination->qiThreshold);
        result.success = true;
        result.maximumQiGained = state.maximumQi - oldMaximumQi;

        const bool major = destinationRealmId != previousRealmId;
        const double totalAttributeGain = major ? destination->majorAttributeGain : destination->smallAttributeGain;
        std::string activeMethodId;
        const auto activeMethod = std::find_if(state.methods.begin(), state.methods.end(),
            [](const auto& methodState) { return methodState.activelyCultivated; });
        if (activeMethod != state.methods.end()) activeMethodId = activeMethod->id;
        for (auto& [attributeId, attributeState] : character.attributes) {
            double multiplier = 1.0;
            if (activeMethod != state.methods.end()) {
                const auto configured = activeMethod->attributeGrowthMultipliers.find(attributeId);
                if (configured != activeMethod->attributeGrowthMultipliers.end())
                    multiplier = std::max(0.0, configured->second);
            }
            const double adjustedGain = totalAttributeGain * multiplier;
            const double baseGain = adjustedGain * destination->baseAttributeShare;
            attributeState.value += baseGain;
            if (!activeMethodId.empty())
                character.cultivationMethodAttributeValues[activeMethodId][attributeId] += adjustedGain - baseGain;
        }
        result.message = "Breakthrough succeeded; current Qi was spent but not restored.";
    } else {
        state.maximumQi = std::max(1.0, state.maximumQi -
            destination->breakthroughQiCost * balance_.cultivation.failedBreakthroughMaxQiLossFraction);
        state.currentQi = std::min(state.currentQi, state.maximumQi);
        result.message = "Breakthrough failed; maximum Qi was damaged.";
    }
    return result;
}

const terra::registry::RealmStageDefinition* CultivationEngine::currentStage(
    const terra::core::CultivationState& state) const {
    const auto& realms = data_.realms();
    const auto realm = std::find_if(realms.begin(), realms.end(),
        [&state](const auto& entry) { return entry.id == state.realmId; });
    if (realm == realms.end() || state.realmStage < 0 ||
        static_cast<std::size_t>(state.realmStage) >= realm->stages.size()) return nullptr;
    return &realm->stages[static_cast<std::size_t>(state.realmStage)];
}

const terra::registry::RealmStageDefinition* CultivationEngine::nextStage(
    const terra::core::CultivationState& state, std::string* nextRealmId, int* nextStageIndex) const {
    const auto& realms = data_.realms();
    const auto realm = std::find_if(realms.begin(), realms.end(),
        [&state](const auto& entry) { return entry.id == state.realmId; });
    if (realm == realms.end()) return nullptr;
    if (static_cast<std::size_t>(state.realmStage + 1) < realm->stages.size()) {
        if (nextRealmId) *nextRealmId = realm->id;
        if (nextStageIndex) *nextStageIndex = state.realmStage + 1;
        return &realm->stages[static_cast<std::size_t>(state.realmStage + 1)];
    }
    const auto nextRealm = std::next(realm);
    if (nextRealm == realms.end() || nextRealm->stages.empty()) return nullptr;
    if (nextRealmId) *nextRealmId = nextRealm->id;
    if (nextStageIndex) *nextStageIndex = 0;
    return &nextRealm->stages.front();
}

double CultivationEngine::trainAttribute(terra::core::Character& character, const std::string& attributeId,
                                         double experience, double gradeGrowthMultiplier) const {
    const auto found = character.attributes.find(attributeId);
    if (found == character.attributes.end() || experience <= 0.0 || gradeGrowthMultiplier <= 0.0) return 0.0;
    auto& state = found->second;
    const double previousValue = state.value;
    state.experience += experience * gradeGrowthMultiplier;
    while (state.experience >= balance_.cultivation.attributeXpBasePerLevel +
        state.value * balance_.cultivation.attributeXpValueScale) {
        state.experience -= balance_.cultivation.attributeXpBasePerLevel +
            state.value * balance_.cultivation.attributeXpValueScale;
        state.value += 1.0;
    }
    return state.value - previousValue;
}

} // namespace terra::systems
