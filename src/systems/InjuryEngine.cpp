#include "InjuryEngine.h"

#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

InjuryEngine::InjuryEngine(const registry::GameDataRegistry& data,
                           const config::BalanceConfig& balance)
    : data_(data), balance_(balance) {}

void InjuryEngine::syncFromCombat(core::Character& character,
                                  const core::Combatant& combatant) const {
    for (auto& [id, node] : character.anatomy.nodes) {
        // Lost limbs and destroyed non-limb parts are permanently disabled
        // until a defined restoration path exists.
        if (node.incapacitated()) {
            node.integrity = 0.0;
            continue;
        }
        const auto health = combatant.anatomyHealth.find(id);
        if (health == combatant.anatomyHealth.end()) continue;
        const double maximum = std::max(0.001, node.maximumIntegrity);
        const double fraction = std::clamp(health->second / maximum, 0.0, 1.0);
        node.integrity = std::clamp(health->second, 0.0, node.maximumIntegrity);
        const bool disposed = combatant.anatomyDismembered.contains(id) &&
            combatant.anatomyDismembered.at(id);
        const bool destroyed = combatant.anatomyDestroyed.contains(id) &&
            combatant.anatomyDestroyed.at(id);
        if (node.integrity <= 0.0 || disposed || destroyed) {
            node.integrity = 0.0;
            if (core::anatomyDismemberableId(id)) node.dismembered = true;
            else if (!core::anatomyRegionId(id) && !node.soulNode) node.destroyed = true;
            continue;
        }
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
        const core::InjurySeverity severity = injury.severity;
        character.injuries.push_back(std::move(injury));
        // Deep soul-node damage also wounds the soul itself.
        if (node.soulNode)
            inflictAilment(character, "soul", severity, "combat:" + id,
                "Soul injury from damage to " + node.name + ".");
    }
    // Live Meridian state / effective maximum Qi follows healed or wounded
    // body condition immediately.
    refreshEffectiveMaximumQi(character);
}

int InjuryEngine::advanceHours(core::Character& character, double hours) const {
    if (!std::isfinite(hours) || hours <= 0.0) return 0;
    int healed = 0;
    for (auto& injury : character.injuries) {
        if (injury.requiresTreatment && !injury.treated) continue;
        injury.healingHoursRemaining = std::max(0.0, injury.healingHoursRemaining - hours);
        if (injury.healingHoursRemaining > 0.0) continue;
        const auto node = character.anatomy.nodes.find(injury.anatomyNode);
        if (node != character.anatomy.nodes.end() && !node->second.incapacitated()) {
            node->second.integrity = node->second.maximumIntegrity;
        }
        ++healed;
    }
    character.injuries.erase(std::remove_if(character.injuries.begin(), character.injuries.end(),
        [](const auto& injury) { return injury.healingHoursRemaining <= 0.0 &&
            (!injury.requiresTreatment || injury.treated); }), character.injuries.end());
    // Ailments tick on the same clock; curses (hoursRemaining < 0) persist
    // until cured and slowly drain maximum Qi.
    refreshEffectiveMaximumQi(character);
    for (auto& ailment : character.ailments) {
        if (ailment.hoursRemaining < 0.0) {
            setEffectiveMaximumQi(character, std::max(1.0,
                character.cultivation.maximumQi *
                    (1.0 - balance_.injury.curseMaxQiDrainPerDay * (hours / 24.0))));
            character.cultivation.currentQi = std::min(character.cultivation.currentQi,
                character.cultivation.maximumQi);
            continue;
        }
        ailment.hoursRemaining = std::max(0.0, ailment.hoursRemaining - hours);
    }
    character.ailments.erase(std::remove_if(character.ailments.begin(), character.ailments.end(),
        [](const core::Ailment& ailment) { return ailment.hoursRemaining == 0.0; }),
        character.ailments.end());
    return healed;
}

bool InjuryEngine::inflictAilment(core::Character& character, const std::string& kind,
                                  core::InjurySeverity severity, const std::string& source,
                                  const std::string& description) const {
    const bool duplicate = std::any_of(character.ailments.begin(), character.ailments.end(),
        [&](const core::Ailment& ailment) {
            return ailment.kind == kind && ailment.source == source;
        });
    if (duplicate) return false;
    core::Ailment ailment;
    ailment.kind = kind;
    ailment.severity = severity;
    ailment.source = source;
    ailment.description = description;
    ailment.id = "ailment_" + kind + "_" + std::to_string(character.ailments.size() + 1);
    if (kind == "curse") {
        ailment.hoursRemaining = -1.0; // permanent until cured
        ailment.totalHours = -1.0;
        ailment.cureTag = "heavenly_medicine";
    } else if (kind == "soul") {
        ailment.hoursRemaining = ailment.totalHours = balance_.injury.soulAilmentHours;
        ailment.cureTag = "soul_elixir";
    } else if (kind == "toxin") {
        ailment.hoursRemaining = ailment.totalHours = balance_.injury.toxinHours;
        ailment.cureTag = "detox";
    } else {
        ailment.kind = "sickness";
        ailment.hoursRemaining = ailment.totalHours = balance_.injury.sicknessHours;
        ailment.cureTag = "clinic";
    }
    character.ailments.push_back(std::move(ailment));
    return true;
}

bool InjuryEngine::cureAilment(core::Character& character, const std::string& cureTag) const {
    for (auto it = character.ailments.begin(); it != character.ailments.end(); ++it) {
        if (it->cureTag != cureTag) continue;
        character.ailments.erase(it);
        return true;
    }
    return false;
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
