#include "InjuryEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

InjuryEngine::InjuryEngine(const registry::GameDataRegistry& data,
                           const config::BalanceConfig& balance)
    : data_(data), balance_(balance) {}

void InjuryEngine::syncFromCombat(core::Character& character,
                                  const core::Combatant& combatant) const {
    for (auto& [id, node] : character.anatomy.nodes) {
        const auto health = combatant.anatomyHealth.find(id);
        if (health == combatant.anatomyHealth.end()) continue;
        const double maximum = std::max(0.001, node.maximumIntegrity);
        const double fraction = std::clamp(health->second / maximum, 0.0, 1.0);
        node.integrity = std::clamp(health->second, 0.0, node.maximumIntegrity);
        if (fraction >= balance_.injury.injuryThresholdFraction) {
            // Light scratches recover fully between exchanges and do not
            // become persistent injuries.
            node.integrity = node.maximumIntegrity;
            continue;
        }

        const bool alreadyInjured = std::any_of(character.injuries.begin(), character.injuries.end(),
            [&id](const auto& injury) { return injury.anatomyNode == id; });
        if (alreadyInjured) continue;

        core::Injury injury;
        injury.anatomyNode = id;
        injury.id = "injury_" + id + "_" + std::to_string(character.injuries.size() + 1);
        if (fraction < balance_.injury.severeThresholdFraction) {
            injury.severity = core::InjurySeverity::Critical;
            injury.healingHoursRemaining = balance_.injury.criticalHealingHours;
            injury.requiresTreatment = true;
            injury.description = "A critical wound in " + node.name + " requires treatment.";
        } else if (fraction < balance_.injury.criticalThresholdFraction) {
            injury.severity = core::InjurySeverity::Severe;
            injury.healingHoursRemaining = balance_.injury.severeHealingHours;
            injury.description = "A severe wound in " + node.name + ".";
        } else {
            injury.severity = core::InjurySeverity::Minor;
            injury.healingHoursRemaining = balance_.injury.minorHealingHours;
            injury.description = "A minor wound in " + node.name + ".";
        }
        injury.type = std::string("combat_") + core::injurySeverityId(injury.severity) + "_wound";
        injury.totalHealingHours = injury.healingHoursRemaining;
        character.injuries.push_back(std::move(injury));
    }
}

int InjuryEngine::advanceHours(core::Character& character, double hours) const {
    if (!std::isfinite(hours) || hours <= 0.0) return 0;
    int healed = 0;
    for (auto& injury : character.injuries) {
        if (injury.requiresTreatment && !injury.treated) continue;
        injury.healingHoursRemaining = std::max(0.0, injury.healingHoursRemaining - hours);
        if (injury.healingHoursRemaining > 0.0) continue;
        const auto node = character.anatomy.nodes.find(injury.anatomyNode);
        if (node != character.anatomy.nodes.end()) node->second.integrity = node->second.maximumIntegrity;
        ++healed;
    }
    character.injuries.erase(std::remove_if(character.injuries.begin(), character.injuries.end(),
        [](const auto& injury) { return injury.healingHoursRemaining <= 0.0 &&
            (!injury.requiresTreatment || injury.treated); }), character.injuries.end());
    return healed;
}

bool InjuryEngine::treat(core::Character& character, const std::string& injuryId) const {
    for (auto& injury : character.injuries) {
        if (injury.id != injuryId) continue;
        injury.treated = true;
        injury.requiresTreatment = false;
        injury.healingHoursRemaining = std::max(0.0,
            injury.healingHoursRemaining * (1.0 - balance_.injury.treatmentHealingFraction));
        return true;
    }
    return false;
}

} // namespace terra::systems
