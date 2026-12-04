#include "NeedsEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

double NeedsEngine::realmNeedMultiplier(const core::Character& character) const {
    const auto found = balance_.needs.realmNeedMultipliers.find(character.cultivation.realmId);
    return found == balance_.needs.realmNeedMultipliers.end() ? 1.0 : std::max(0.0, found->second);
}

double NeedsEngine::realmFatigueMultiplier(const core::Character& character) const {
    const auto found = balance_.needs.realmFatigueMultipliers.find(character.cultivation.realmId);
    return found == balance_.needs.realmFatigueMultipliers.end() ? 1.0 : std::max(0.0, found->second);
}

double NeedsEngine::fatigueMultiplier(const core::Character& character) const {
    const double threshold = balance_.needs.fatigueDebuffThreshold;
    if (threshold <= 0.0) return 1.0;
    const double fatigue = character.needs.limitingFatigue();
    if (fatigue >= threshold) return 1.0;
    const double fraction = std::clamp(fatigue / threshold, 0.0, 1.0);
    return std::clamp(1.0 - (1.0 - fraction) * balance_.needs.fatigueDebuffScale, 0.05, 1.0);
}

void NeedsEngine::advanceHours(core::Character& character, double hours,
                               core::ActivityKind kind) const {
    if (!std::isfinite(hours) || hours <= 0.0) return;
    auto& needs = character.needs;
    const double needMultiplier = realmNeedMultiplier(character);
    needs.hunger += balance_.needs.hungerPerHour * hours * needMultiplier;
    needs.sleepNeed += balance_.needs.sleepPerHour * hours * needMultiplier;

    if (kind == core::ActivityKind::Sleep) {
        needs.sleepNeed -= balance_.needs.sleepSleepRecoveryPerHour * hours;
        needs.physicalFatigue += balance_.needs.sleepPhysicalRecoveryPerHour * hours;
        needs.mentalFatigue += balance_.needs.sleepMentalRecoveryPerHour * hours;
    } else {
        const double fatigueMultiplier = realmFatigueMultiplier(character);
        switch (kind) {
        case core::ActivityKind::TechniqueTraining:
        case core::ActivityKind::Activity:
            needs.physicalFatigue -= balance_.needs.activityPhysicalCostPerHour * hours *
                fatigueMultiplier;
            needs.mentalFatigue -= balance_.needs.activityMentalCostPerHour * hours *
                fatigueMultiplier;
            break;
        case core::ActivityKind::AffinityStudy:
            needs.mentalFatigue -= balance_.needs.studyMentalCostPerHour * hours *
                fatigueMultiplier;
            break;
        case core::ActivityKind::Meditation:
            needs.mentalFatigue -= balance_.needs.meditationMentalCostPerHour * hours *
                fatigueMultiplier;
            break;
        case core::ActivityKind::Wait:
        case core::ActivityKind::None:
        case core::ActivityKind::Sleep:
            needs.physicalFatigue += balance_.needs.passivePhysicalRecoveryPerHour * hours;
            needs.mentalFatigue += balance_.needs.passiveMentalRecoveryPerHour * hours;
            break;
        }
    }
    needs.hunger = std::clamp(needs.hunger, 0.0, 100.0);
    needs.sleepNeed = std::clamp(needs.sleepNeed, 0.0, 100.0);
    needs.physicalFatigue = std::clamp(needs.physicalFatigue, 0.0, 100.0);
    needs.mentalFatigue = std::clamp(needs.mentalFatigue, 0.0, 100.0);
}

void NeedsEngine::eat(core::Character& character, double hungerReduction) const {
    character.needs.hunger = std::clamp(character.needs.hunger - std::max(0.0, hungerReduction),
        0.0, 100.0);
}

} // namespace terra::systems
