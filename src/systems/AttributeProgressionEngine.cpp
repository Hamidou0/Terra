#include "AttributeProgressionEngine.h"

#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace terra::systems {
namespace {
std::string attributeName(const registry::GameDataRegistry& data, const std::string& attributeId) {
    for (const auto& attribute : data.attributes()) {
        if (attribute.id == attributeId) return attribute.name;
    }
    return attributeId;
}

std::string fixed(double value, int precision = 2) {
    std::ostringstream stream;
    stream.setf(std::ios::fixed);
    stream.precision(precision);
    stream << value;
    return stream.str();
}
} // namespace

AttributeProgressionEngine::AttributeProgressionEngine(const registry::GameDataRegistry& data,
                                                       const config::BalanceConfig& balance)
    : data_(data), balance_(balance), cultivation_(data, balance),
      techniqueProgression_(data, balance), affinityProgression_(data, balance) {}

double AttributeProgressionEngine::potentialGrowthMultiplier(const core::Character& character,
                                                             const std::string& attributeId) const {
    const auto found = character.attributes.find(attributeId);
    if (found == character.attributes.end()) return 1.0;
    const auto* grade = data_.grade(found->second.potentialGrade);
    return grade ? std::max(0.0, grade->growthMultiplier) : 1.0;
}

double AttributeProgressionEngine::usualMaximum(const core::Character& character,
                                                const std::string& attributeId) const {
    const auto found = character.attributes.find(attributeId);
    if (found == character.attributes.end()) return 0.0;
    const auto* grade = data_.grade(found->second.potentialGrade);
    return data_.averageHumanNumericValue() *
        (grade ? std::max(0.0, grade->maximumMultiplier) : 1.0);
}

double AttributeProgressionEngine::estimateValueGain(const core::AttributeState& state,
                                                     double experienceApplied,
                                                     double usualMaximum) const {
    if (!std::isfinite(experienceApplied) || experienceApplied <= 0.0) return 0.0;
    double value = state.value;
    double experience = state.experience + experienceApplied;
    double gained = 0.0;
    while (true) {
        const double threshold = balance_.cultivation.attributeXpBasePerLevel +
            value * balance_.cultivation.attributeXpValueScale;
        if (threshold <= 0.0) break;
        double cost = threshold;
        if (value >= usualMaximum) {
            const double beyond = balance_.cultivation.beyondCeilingFactor;
            if (beyond <= 0.0) break;
            cost = threshold / beyond;
        }
        if (experience < cost) break;
        experience -= cost;
        value += 1.0;
        gained += 1.0;
    }
    return gained;
}

void AttributeProgressionEngine::appendEstimate(const registry::TechniqueDefinition& technique,
                                                double hours, const core::Character& character,
                                                AttributeProgressionResult& result) const {
    const double trainingFactor = deliberateTrainingInsightFactor(character, technique);
    for (const auto& [attributeId, rate] : technique.attributeXpPerHour) {
        if (rate <= 0.0) continue;
        const bool anatomyChannel = isAnatomyProgressionChannel(attributeId);
        const auto found = character.attributes.find(attributeId);
        if (!anatomyChannel && found == character.attributes.end()) continue;
        AttributeXpGain gain;
        gain.attributeId = attributeId;
        gain.attributeName = attributeName(data_, attributeId);
        gain.creditedHours = hours;
        gain.rawExperience = rate * hours;
        if (anatomyChannel) {
            gain.experienceApplied = gain.rawExperience * trainingFactor;
            gain.valueGained = gain.experienceApplied / 10.0;
        } else {
            gain.experienceApplied = gain.rawExperience * trainingFactor *
                potentialGrowthMultiplier(character, attributeId) *
                learningInsightFactor(balance_, character);
            gain.valueGained = estimateValueGain(found->second, gain.experienceApplied,
                usualMaximum(character, attributeId));
        }
        result.gains.push_back(std::move(gain));
    }
}

double AttributeProgressionEngine::deliberateTrainingInsightFactor(
        const core::Character& character, const registry::TechniqueDefinition& technique) const {
    if (technique.role == "training") return 1.0;
    const auto& benchmarks = balance_.technique.trainingInsightBenchmarks;
    const std::size_t rankIndex = static_cast<std::size_t>(
        std::max(1, technique.rank) - 1);
    const double benchmark = benchmarks.empty() ? 8.0 :
        benchmarks[std::min(rankIndex, benchmarks.size() - 1)];
    const auto mastery = techniqueProgression_.masteryFor(character, technique);
    const double softCap = std::max(0.001, benchmark +
        balance_.technique.trainingInsightMasteryIncrement *
            std::max(0, mastery.rank - 1));
    const double insight = std::max(0.0,
        core::effectiveAttributeValue(character, "insight"));
    const double ratio = insight / softCap;
    if (ratio < 1.0) {
        return std::clamp(std::max(balance_.technique.trainingInsightFloor,
            std::pow(ratio, balance_.technique.trainingInsightExponent)), 0.05, 1.0);
    }
    return 1.0 + balance_.technique.trainingInsightOverageScale * (1.0 - 1.0 / ratio);
}

AttributeProgressionResult AttributeProgressionEngine::estimateTechniqueTraining(
    const core::Character& character, const std::string& techniqueId, double hours,
    double sessionMultiplier) const {
    AttributeProgressionResult result;
    const auto resolvedTechnique = techniqueProgression_.resolveTechnique(character, techniqueId);
    const auto* technique = resolvedTechnique ? &*resolvedTechnique : nullptr;
    if (!technique) {
        result.message = "Unknown technique: " + techniqueId + ".";
        return result;
    }
    if (!std::isfinite(hours) || hours <= 0.0) {
        result.message = "Choose a positive training duration.";
        return result;
    }
    appendEstimate(*technique, hours * std::max(0.0, sessionMultiplier), character, result);
    if (result.gains.empty()) {
        result.message = technique->name + " has no configured attribute XP rates.";
        return result;
    }
    result.success = true;
    result.message = technique->name + " for " + fixed(hours, 0) + " h projects " +
        formatGains(result) + ".";
    return result;
}

AttributeProgressionResult AttributeProgressionEngine::trainTechnique(
    core::Character& character, const std::string& techniqueId, double hours,
    double sessionMultiplier) {
    AttributeProgressionResult result;
    const auto resolvedTechnique = techniqueProgression_.resolveTechnique(character, techniqueId);
    const auto* technique = resolvedTechnique ? &*resolvedTechnique : nullptr;
    if (!technique) {
        result.message = "Unknown technique: " + techniqueId + ".";
        return result;
    }
    if (!std::isfinite(hours) || hours <= 0.0) {
        result.message = "Choose a positive training duration.";
        return result;
    }
    const double trainFactor = deliberateTrainingInsightFactor(character, *technique) *
        std::max(0.0, sessionMultiplier);

    for (const auto& [attributeId, rate] : technique->attributeXpPerHour) {
        if (rate <= 0.0) continue;
        const bool anatomyChannel = isAnatomyProgressionChannel(attributeId);
        const auto found = character.attributes.find(attributeId);
        if (!anatomyChannel && found == character.attributes.end()) continue;
        AttributeXpGain gain;
        gain.attributeId = attributeId;
        gain.attributeName = attributeName(data_, attributeId);
        gain.creditedHours = hours;
        gain.rawExperience = rate * hours;
        const double multiplier = trainFactor * (anatomyChannel ? 1.0
            : potentialGrowthMultiplier(character, attributeId) *
                learningInsightFactor(balance_, character));
        gain.experienceApplied = gain.rawExperience * multiplier;
        gain.valueGained = cultivation_.trainAttribute(character, attributeId,
            gain.rawExperience, multiplier, technique->bodyXpShares);
        character.attributeCreationXp[attributeId] += gain.rawExperience;
        result.gains.push_back(std::move(gain));
    }

    if (result.gains.empty()) {
        result.message = technique->name + " has no configured attribute XP rates.";
        return result;
    }
    result.success = true;
    result.message = "Trained " + technique->name + " for " + fixed(hours, 0) + " h: " +
        formatGains(result) + ".";
    const auto mastery = techniqueProgression_.awardTraining(character, techniqueId, hours,
        trainFactor);
    if (mastery.success) result.message += " " + mastery.message;
    const auto affinity = affinityProgression_.awardCombatUse(character, *technique);
    if (affinity.success) result.message += " " + affinity.message;
    // Deliberate technique practice gently tempers the Meridian channel; an
    // explicit meridian body share deepens it further through the same hook.
    const double meridianShare = technique->bodyXpShares.contains("meridians")
        ? std::max(0.0, technique->bodyXpShares.at("meridians")) : 0.0;
    awardMeridianQuality(character, hours * (0.001 + 0.02 * meridianShare), data_);
    return result;
}

AttributeProgressionResult AttributeProgressionEngine::estimateRates(
    const core::Character& character, const std::unordered_map<std::string, double>& rates,
    double hours) const {
    AttributeProgressionResult result;
    if (!std::isfinite(hours) || hours <= 0.0) {
        result.message = "Choose a positive duration.";
        return result;
    }
    for (const auto& [attributeId, rate] : rates) {
        if (rate <= 0.0) continue;
        const auto found = character.attributes.find(attributeId);
        if (found == character.attributes.end()) continue;
        AttributeXpGain gain;
        gain.attributeId = attributeId;
        gain.attributeName = attributeName(data_, attributeId);
        gain.creditedHours = hours;
        gain.rawExperience = rate * hours;
        gain.experienceApplied = gain.rawExperience * potentialGrowthMultiplier(character, attributeId) *
            learningInsightFactor(balance_, character);
        gain.valueGained = estimateValueGain(found->second, gain.experienceApplied,
            usualMaximum(character, attributeId));
        result.gains.push_back(std::move(gain));
    }
    if (result.gains.empty()) {
        result.message = "No attribute XP rates are configured.";
        return result;
    }
    result.success = true;
    result.message = "Projected for " + fixed(hours, 0) + " h: " + formatGains(result) + ".";
    return result;
}

AttributeProgressionResult AttributeProgressionEngine::trainRates(
    core::Character& character, const std::unordered_map<std::string, double>& rates,
    double hours, const std::unordered_map<std::string, double>& bodyXpShares) {
    AttributeProgressionResult result;
    if (!std::isfinite(hours) || hours <= 0.0) {
        result.message = "Choose a positive duration.";
        return result;
    }
    for (const auto& [attributeId, rate] : rates) {
        if (rate <= 0.0) continue;
        const bool anatomyChannel = isAnatomyProgressionChannel(attributeId);
        const auto found = character.attributes.find(attributeId);
        if (!anatomyChannel && found == character.attributes.end()) continue;
        AttributeXpGain gain;
        gain.attributeId = attributeId;
        gain.attributeName = attributeName(data_, attributeId);
        gain.creditedHours = hours;
        gain.rawExperience = rate * hours;
        const double multiplier = anatomyChannel ? 1.0
            : potentialGrowthMultiplier(character, attributeId) *
                learningInsightFactor(balance_, character);
        gain.experienceApplied = gain.rawExperience * multiplier;
        gain.valueGained = cultivation_.trainAttribute(character, attributeId,
            gain.rawExperience, multiplier, bodyXpShares);
        character.attributeCreationXp[attributeId] += gain.rawExperience;
        result.gains.push_back(std::move(gain));
    }
    if (result.gains.empty()) {
        result.message = "No attribute XP rates are configured.";
        return result;
    }
    const double meridianShare = bodyXpShares.contains("meridians")
        ? std::max(0.0, bodyXpShares.at("meridians")) : 0.0;
    if (meridianShare > 0.0)
        awardMeridianQuality(character, hours * 0.02 * meridianShare, data_);
    result.success = true;
    result.message = "Trained for " + fixed(hours, 0) + " h: " + formatGains(result) + ".";
    return result;
}

void AttributeProgressionEngine::beginCombatEncounter() {
    combatHoursByAttribute_.clear();
}

AttributeProgressionResult AttributeProgressionEngine::awardCombatTechnique(
    core::Character& character, const std::string& techniqueId) {
    AttributeProgressionResult result;
    const auto resolvedTechnique = techniqueProgression_.resolveTechnique(character, techniqueId);
    const auto* technique = resolvedTechnique ? &*resolvedTechnique : nullptr;
    if (!technique) {
        result.message = "Unknown technique: " + techniqueId + ".";
        return result;
    }
    if (technique->role != "offense" && technique->role != "defense") {
        result.message = technique->name + " does not earn combat technique XP.";
        return result;
    }

    const double hoursPerUse = std::max(0.0, balance_.cultivation.combatTechniqueXpHoursPerUse);
    const double cap = std::max(0.0, balance_.cultivation.combatTechniqueXpAttributeHourCap);
    if (hoursPerUse <= 0.0 || cap <= 0.0) {
        result.message = "Combat technique XP is disabled by balance configuration.";
        return result;
    }

    for (const auto& [attributeId, rate] : technique->attributeXpPerHour) {
        if (rate <= 0.0) continue;
        const bool anatomyChannel = isAnatomyProgressionChannel(attributeId);
        const auto found = character.attributes.find(attributeId);
        if (!anatomyChannel && found == character.attributes.end()) continue;
        const double creditedBefore = combatHoursByAttribute_[attributeId];
        const double remaining = std::max(0.0, cap - creditedBefore);
        const double credited = std::min(hoursPerUse, remaining);

        AttributeXpGain gain;
        gain.attributeId = attributeId;
        gain.attributeName = attributeName(data_, attributeId);
        gain.creditedHours = credited;
        gain.rawExperience = rate * credited;
        if (credited > 0.0) {
            const double multiplier = anatomyChannel ? 1.0
                : potentialGrowthMultiplier(character, attributeId) *
                    learningInsightFactor(balance_, character);
            gain.experienceApplied = gain.rawExperience * multiplier;
            gain.valueGained = cultivation_.trainAttribute(character, attributeId,
                gain.rawExperience, multiplier, technique->bodyXpShares);
            character.attributeCreationXp[attributeId] += gain.rawExperience;
            combatHoursByAttribute_[attributeId] = creditedBefore + credited;
        }
        gain.capped = credited < hoursPerUse;
        result.anyCapped = result.anyCapped || gain.capped;
        result.gains.push_back(std::move(gain));
    }

    if (result.gains.empty()) {
        result.message = technique->name + " has no configured attribute XP rates.";
        return result;
    }
    result.success = true;
    result.message = "Combat XP from " + technique->name + ": " + formatGains(result) + ".";
    if (result.anyCapped)
        result.message += " Encounter cap: " + fixed(cap, 0) + " credited hours per attribute.";
    const auto mastery = techniqueProgression_.awardUse(character, techniqueId);
    if (mastery.success) result.message += " " + mastery.message;
    const auto affinity = affinityProgression_.awardCombatUse(character, *technique);
    if (affinity.success) result.message += " " + affinity.message;
    const double meridianShare = technique->bodyXpShares.contains("meridians")
        ? std::max(0.0, technique->bodyXpShares.at("meridians")) : 0.0;
    awardMeridianQuality(character, hoursPerUse *
        (0.001 + 0.02 * meridianShare), data_);
    return result;
}

double AttributeProgressionEngine::creditedCombatHours(const std::string& attributeId) const {
    const auto found = combatHoursByAttribute_.find(attributeId);
    return found == combatHoursByAttribute_.end() ? 0.0 : found->second;
}

double AttributeProgressionEngine::remainingCombatHours(const std::string& attributeId) const {
    return std::max(0.0, combatHourCap() - creditedCombatHours(attributeId));
}

std::string AttributeProgressionEngine::formatGains(const AttributeProgressionResult& result) {
    std::ostringstream stream;
    bool first = true;
    for (const auto& gain : result.gains) {
        if (!first) stream << ", ";
        first = false;
        stream << gain.attributeName << " +" << fixed(gain.experienceApplied);
        if (gain.creditedHours > 0.0 && gain.creditedHours != 1.0)
            stream << " (" << fixed(gain.creditedHours, 0) << " h)";
        stream << " XP";
        if (gain.valueGained > 0.0)
            stream << " [+" << fixed(gain.valueGained, 0) << " value]";
        if (gain.capped) stream << " [encounter cap]";
    }
    return stream.str();
}

std::string techniqueXpRatesText(const registry::GameDataRegistry& data,
                                 const registry::TechniqueDefinition& technique) {
    std::ostringstream stream;
    bool first = true;
    for (const auto& [attributeId, rate] : technique.attributeXpPerHour) {
        if (rate <= 0.0) continue;
        if (!first) stream << ", ";
        first = false;
        stream << attributeName(data, attributeId) << " " << fixed(rate) << " XP/h";
    }
    return stream.str();
}

} // namespace terra::systems
