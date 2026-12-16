#include "NeedsEngine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace terra::systems {

double NeedsEngine::realmNeedMultiplier(const core::Character& character) const {
    const auto found = balance_.needs.realmNeedMultipliers.find(character.cultivation.realmId);
    return found == balance_.needs.realmNeedMultipliers.end() ? 1.0 : std::max(0.0, found->second);
}

double NeedsEngine::realmFatigueMultiplier(const core::Character& character) const {
    const auto found = balance_.needs.realmFatigueMultipliers.find(character.cultivation.realmId);
    return found == balance_.needs.realmFatigueMultipliers.end() ? 1.0 : std::max(0.0, found->second);
}

double NeedsEngine::enduranceHours(const core::Character& character) const {
    const double physStamina =
        std::max(0.0, core::effectiveAttributeValue(character, "physical_stamina"));
    const double constitution =
        std::max(0.0, core::effectiveAttributeValue(character, "constitution"));
    double realmMultiplier = 1.0;
    if (character.cultivation.realmId == "qi_condensation") {
        realmMultiplier = 1.5 + std::max(0, character.cultivation.realmStage) * 0.4;
    } else if (const auto found =
                   balance_.needs.realmEnduranceMultipliers.find(
                       character.cultivation.realmId);
               found != balance_.needs.realmEnduranceMultipliers.end()) {
        realmMultiplier = std::max(0.0, found->second);
    }
    return std::max(1.0, (balance_.needs.enduranceBaseHours +
                         physStamina * balance_.needs.endurancePerPhysicalStamina +
                         constitution * balance_.needs.endurancePerConstitution) *
                        realmMultiplier *
                        (0.6 + 0.4 * character.anatomy.physicalHealthFraction()));
}

double NeedsEngine::sleepDebtFatigueMultiplier(const core::Character& character) const {
    const double threshold = sleepDebtThresholdHours(character);
    if (threshold <= 0.0 || character.needs.hoursAwake <= threshold) return 1.0;
    const double ratio = (character.needs.hoursAwake - threshold) / threshold;
    return 1.0 + balance_.needs.sleepDeprivationFatigueScale *
        std::pow(ratio, balance_.needs.sleepDeprivationFatigueExponent);
}

double NeedsEngine::sleepDebtThresholdHours(const core::Character& character) const {
    const auto found = balance_.needs.sleepDebtThresholdHours.find(
        character.cultivation.realmId);
    if (found != balance_.needs.sleepDebtThresholdHours.end() && !found->second.empty()) {
        const int stage = std::clamp(character.cultivation.realmStage, 0,
            static_cast<int>(found->second.size()) - 1);
        return std::max(0.0, found->second[static_cast<std::size_t>(stage)]);
    }
    return std::max(0.0, balance_.needs.sleepDebtDefaultThresholdHours);
}

double NeedsEngine::hungerAttributeMultiplier(const core::Character& character) const {
    const double threshold = balance_.needs.hungerDebuffThreshold;
    const double hunger = character.needs.hunger;
    if (hunger <= threshold) return 1.0;
    const double span = 100.0 - threshold;
    if (span <= 0.0) return 1.0;
    const double ratio = std::clamp((hunger - threshold) / span, 0.0, 1.0);
    const double penalty = balance_.needs.hungerDebuffScale *
        std::pow(ratio, balance_.needs.hungerDebuffExponent);
    return std::clamp(1.0 - penalty, 1.0 - balance_.needs.hungerDebuffScale, 1.0);
}

double NeedsEngine::fatigueAttributeMultiplier(const core::Character& character) const {
    const double threshold = balance_.needs.fatigueDebuffThreshold;
    if (threshold <= 0.0) return 1.0;
    const double fatigue = character.needs.limitingFatigue();
    if (fatigue >= threshold) return 1.0;
    const double missing = std::clamp(1.0 - fatigue / threshold, 0.0, 1.0);
    const double penalty = balance_.needs.fatigueDebuffScale *
        std::pow(missing, balance_.needs.fatigueDebuffExponent);
    return std::clamp(1.0 - penalty, 1.0 - balance_.needs.fatigueDebuffScale, 1.0);
}

double NeedsEngine::sleepAttributeMultiplier(const core::Character& character) const {
    const double threshold = sleepDebtThresholdHours(character);
    if (threshold <= 0.0 || character.needs.hoursAwake <= threshold) return 1.0;
    const double ratio = std::clamp(
        (character.needs.hoursAwake - threshold) / threshold, 0.0, 1.0);
    const double penalty = balance_.needs.sleepDebtDebuffScale *
        std::pow(ratio, balance_.needs.sleepDebtDebuffExponent);
    return std::clamp(1.0 - penalty, 1.0 - balance_.needs.sleepDebtDebuffScale, 1.0);
}

double NeedsEngine::attributeMultiplier(const core::Character& character) const {
    return std::clamp(hungerAttributeMultiplier(character) *
        fatigueAttributeMultiplier(character) *
        sleepAttributeMultiplier(character), 0.05, 1.0);
}

void NeedsEngine::refreshCondition(core::Character& character) const {
    const double threshold = sleepDebtThresholdHours(character);
    auto& needs = character.needs;
    needs.sleepNeed = threshold > 0.0
        ? std::clamp(needs.hoursAwake / threshold * 100.0, 0.0, 100.0) : 0.0;
    needs.hungerAttributeMultiplier = hungerAttributeMultiplier(character);
    needs.fatigueAttributeMultiplier = fatigueAttributeMultiplier(character);
    needs.sleepAttributeMultiplier = sleepAttributeMultiplier(character);
    needs.conditionAttributeMultiplier = attributeMultiplier(character);
}

void NeedsEngine::advanceHours(core::Character& character, double hours,
                               core::ActivityKind kind,
                               double sleepRecoveryMultiplier) const {
    if (!std::isfinite(hours) || hours <= 0.0) return;
    auto& needs = character.needs;
    const double needMultiplier = realmNeedMultiplier(character);
    needs.hunger += balance_.needs.hungerPerHour * hours * needMultiplier;

    if (kind == core::ActivityKind::Sleep) {
        // Bed quality may exceed 1.0 (finer bed recovers fatigue faster), but
        // sleep-debt payback never exceeds the plain sheltered rate.
        const double recovery = std::clamp(sleepRecoveryMultiplier, 0.0, 2.0);
        const double debtRecovery = std::min(recovery, 1.0);
        needs.physicalFatigue += balance_.needs.sleepPhysicalRecoveryPerHour * hours *
            recovery;
        needs.mentalFatigue += balance_.needs.sleepMentalRecoveryPerHour * hours *
            recovery;
        // A full block of consecutive sleep resets the awake clock outright.
        // Shorter rests only pay back the hours actually slept (reduced by
        // sleep quality), so interrupted naps do not wipe out sleep debt.
        needs.consecutiveSleepHours += hours;
        if (balance_.needs.sleepResetConsecutiveHours <= 0.0 ||
            needs.consecutiveSleepHours + 1.0e-9 >=
                balance_.needs.sleepResetConsecutiveHours) {
            needs.hoursAwake = 0.0;
        } else {
            needs.hoursAwake = std::max(0.0, needs.hoursAwake -
                balance_.needs.sleepDebtRecoveryHoursPerSleepHour * hours * debtRecovery);
        }
    } else {
        needs.consecutiveSleepHours = 0.0;
        needs.hoursAwake += balance_.needs.sleepDebtHoursPerAwakeHour * hours;
        const double fatigueMultiplier = realmFatigueMultiplier(character) *
            sleepDebtFatigueMultiplier(character);
        switch (kind) {
        case core::ActivityKind::Travel: {
            const double drain = (100.0 / enduranceHours(character)) * hours *
                sleepDebtFatigueMultiplier(character);
            needs.physicalFatigue -= drain;
            needs.mentalFatigue -= drain * 0.3;
            break;
        }
        case core::ActivityKind::TechniqueTraining:
        case core::ActivityKind::Gather:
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
    // Divine Sense pool: regenerates over time, faster asleep/meditating;
    // outdoor (rough) sleep slows the sleep bonus like other recovery.
    {
        double dsRate = balance_.perception.divineSenseRecoveryPerHour;
        if (kind == core::ActivityKind::Sleep)
            dsRate *= balance_.perception.divineSenseSleepRecoveryMultiplier *
                std::clamp(sleepRecoveryMultiplier, 0.05, 2.0);
        else if (kind == core::ActivityKind::Meditation)
            dsRate *= balance_.perception.divineSenseMeditationRecoveryMultiplier;
        // Soul injuries and curses blunt Divine Sense recovery.
        for (const auto& ailment : character.ailments)
            if (ailment.kind == "soul" || ailment.kind == "curse") dsRate *= 0.5;
        // Toxins and sickness sap the body hour by hour.
        for (const auto& ailment : character.ailments) {
            if (ailment.kind != "toxin" && ailment.kind != "sickness") continue;
            needs.physicalFatigue -= balance_.injury.ailmentFatiguePerHour * hours;
            needs.mentalFatigue -= balance_.injury.ailmentFatiguePerHour * hours;
        }
        character.divineSense.maximum = divineSenseMaximum(character);
        character.divineSense.current = std::clamp(
            character.divineSense.current + dsRate * hours,
            0.0, character.divineSense.maximum);
    }
    // Out-of-combat Physical Stamina: regenerates over time; sleep restores.
    {
        const double staminaMax = physicalStaminaMaximum(character);
        if (character.currentPhysicalStamina < 0.0)
            character.currentPhysicalStamina = staminaMax;
        if (kind == core::ActivityKind::Sleep) {
            character.currentPhysicalStamina = staminaMax;
        } else {
            character.currentPhysicalStamina = std::clamp(
                character.currentPhysicalStamina +
                    staminaMax * balance_.needs.staminaRecoveryPerHourFraction * hours,
                0.0, staminaMax);
        }
    }
    needs.hunger = std::clamp(needs.hunger, 0.0, 100.0);
    needs.physicalFatigue = std::clamp(needs.physicalFatigue, 0.0, 100.0);
    needs.mentalFatigue = std::clamp(needs.mentalFatigue, 0.0, 100.0);
    needs.hoursAwake = std::clamp(needs.hoursAwake, 0.0, 1.0e9);
    refreshCondition(character);
}

double NeedsEngine::divineSenseMaximum(const core::Character& character) const {
    const double ds = std::max(0.0, core::effectiveAttributeValue(character, "divine_sense"));
    return balance_.perception.divineSensePoolBase +
        ds * balance_.perception.divineSensePoolPerPoint +
        std::max(0, character.cultivation.realmRank) *
            balance_.perception.divineSensePoolPerRealmRank;
}

double NeedsEngine::physicalStaminaMaximum(const core::Character& character) const {
    const double stamina = std::max(0.0,
        core::effectiveAttributeValue(character, "physical_stamina"));
    return std::max(1.0, stamina * balance_.derived.physicalStaminaMultiplier);
}

void NeedsEngine::refreshDivineSense(core::Character& character) const {
    character.divineSense.maximum = divineSenseMaximum(character);
    character.divineSense.current = std::clamp(character.divineSense.current,
        0.0, character.divineSense.maximum);
    if (character.currentPhysicalStamina < 0.0)
        character.currentPhysicalStamina = physicalStaminaMaximum(character);
    character.currentPhysicalStamina = std::clamp(character.currentPhysicalStamina,
        0.0, physicalStaminaMaximum(character));
}

bool NeedsEngine::spendDivineSense(core::Character& character, double amount) const {
    if (amount <= 0.0) return true;
    refreshDivineSense(character);
    if (character.divineSense.current + 1.0e-9 < amount) return false;
    character.divineSense.current -= amount;
    return true;
}

void NeedsEngine::eat(core::Character& character, double hungerReduction) const {
    character.needs.hunger = std::clamp(character.needs.hunger - std::max(0.0, hungerReduction),
        0.0, 100.0);
    refreshCondition(character);
}

} // namespace terra::systems
