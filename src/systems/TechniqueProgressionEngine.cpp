#include "TechniqueProgressionEngine.h"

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

TechniqueProgressionEngine::TechniqueProgressionEngine(const registry::GameDataRegistry& data,
                                                       const config::BalanceConfig& balance)
    : data_(data), balance_(balance), cultivation_(data, balance) {}

core::TechniqueMasteryState& TechniqueProgressionEngine::ensureState(
    core::Character& character, const registry::TechniqueDefinition& technique) const {
    auto found = character.techniqueMastery.find(technique.id);
    if (found == character.techniqueMastery.end()) {
        core::TechniqueMasteryState state;
        state.techniqueId = technique.id;
        state.rank = std::max(1, technique.rank);
        found = character.techniqueMastery.emplace(technique.id, std::move(state)).first;
    }
    if (found->second.rank < 1) found->second.rank = std::max(1, technique.rank);
    if (found->second.masteryLevel < 0) found->second.masteryLevel = 0;
    if (found->second.masteryExperience < 0.0) found->second.masteryExperience = 0.0;
    return found->second;
}

core::TechniqueMasteryState TechniqueProgressionEngine::masteryFor(
    const core::Character& character, const registry::TechniqueDefinition& technique) const {
    const auto found = character.techniqueMastery.find(technique.id);
    if (found != character.techniqueMastery.end()) return found->second;
    core::TechniqueMasteryState state;
    state.techniqueId = technique.id;
    state.rank = std::max(1, technique.rank);
    return state;
}

double TechniqueProgressionEngine::experienceToNextLevel(
    const core::Character& character, const core::TechniqueMasteryState& state, int maxLevel) const {
    (void)character;
    if (state.masteryLevel >= maxLevel) return 0.0;
    return std::max(0.0, balance_.technique.masteryXpBasePerLevel +
        state.masteryLevel * balance_.technique.masteryXpLevelScale);
}

core::CombatSkill TechniqueProgressionEngine::combatSkill(
    const core::Character& character, const registry::TechniqueDefinition& technique) const {
    const auto state = masteryFor(character, technique);
    const double masteryMultiplier = std::max(0.0,
        1.0 + state.masteryLevel * balance_.technique.masteryStatPerLevel);
    const int baseRank = std::max(1, technique.rank);
    const double rankMultiplier = std::pow(std::max(0.0, balance_.technique.rankStatMultiplier),
        std::max(0, state.rank - baseRank));
    const double flawFactor = state.flawed
        ? std::clamp(1.0 - 0.30 * std::clamp(state.flawSeverity, 0.0, 1.0), 0.05, 1.0) : 1.0;
    const double statMultiplier = masteryMultiplier * rankMultiplier * flawFactor;
    const double speedMultiplier = std::max(0.0,
        1.0 + state.masteryLevel * balance_.technique.masterySpeedPerLevel);

    double elementMultiplier = 1.0;
    double qiCostMultiplier = 1.0;
    if (!technique.elementId.empty()) {
        const auto affinity = character.affinities.find(technique.elementId);
        if (affinity != character.affinities.end()) {
            bool suppressed = false;
            for (const auto& injury : character.injuries)
                if (injury.severity != core::InjurySeverity::Minor &&
                    injury.healingHoursRemaining > 0.0)
                    suppressed = true;
            const double value = std::max(0.0, affinity->second.currentValue) *
                (suppressed ? balance_.affinity.injurySuppressionFactor : 1.0);
            elementMultiplier = 1.0 + value * balance_.affinity.techniqueDamagePerPoint;
            qiCostMultiplier = std::max(balance_.affinity.techniqueMinimumQiCostMultiplier,
                1.0 - value * balance_.affinity.techniqueQiCostReductionPerPoint);
        }
    }

    double anatomyCondition = 1.0;
    std::string blockedNode;
    if (!technique.combatAnatomyNodes.empty()) {
        for (const auto& nodeId : technique.combatAnatomyNodes) {
            const auto node = character.anatomy.nodes.find(nodeId);
            const double condition = node == character.anatomy.nodes.end()
                ? 0.0
                : std::clamp(node->second.integrity /
                    std::max(0.001, node->second.maximumIntegrity), 0.0, 1.0);
            if (condition < anatomyCondition) {
                anatomyCondition = condition;
                blockedNode = nodeId;
            }
        }
    }
    const bool anatomyUsable = anatomyCondition >= balance_.injury.minimumLimbCondition;

    core::CombatSkill skill;
    skill.id = technique.id;
    skill.name = technique.name;
    skill.elementId = technique.elementId;
    skill.targetingBonuses = technique.targetingBonuses;
    skill.defensive = technique.role == "defense";
    skill.physicalDamage = technique.physicalDamage * statMultiplier * elementMultiplier * anatomyCondition;
    skill.soulDamage = technique.soulDamage * statMultiplier * elementMultiplier * anatomyCondition;
    skill.physicalDefense = technique.physicalDefense * statMultiplier * elementMultiplier * anatomyCondition;
    skill.soulDefense = technique.soulDefense * statMultiplier * elementMultiplier * anatomyCondition;
    skill.qiCost = technique.qiCost * qiCostMultiplier;
    skill.staminaCost = technique.staminaCost;
    skill.speed = technique.speed * speedMultiplier;
    skill.anatomyUsable = anatomyUsable;
    skill.anatomyCondition = anatomyCondition;
    if (!anatomyUsable) {
        const auto* node = data_.anatomyNode(blockedNode);
        skill.anatomyBlockReason = technique.name + " cannot be used: " +
            (node ? node->name : blockedNode) + " is below " +
            std::to_string(static_cast<int>(balance_.injury.minimumLimbCondition * 100.0)) +
            "% integrity.";
    }
    return skill;
}

TechniqueMasteryGain TechniqueProgressionEngine::awardUse(core::Character& character,
                                                          const std::string& techniqueId) {
    const auto* technique = data_.technique(techniqueId);
    if (!technique) {
        TechniqueMasteryGain result;
        result.message = "Unknown technique: " + techniqueId + ".";
        return result;
    }
    auto result = awardExperience(character, *technique, balance_.technique.masteryXpPerUse);
    cultivation_.awardMethodExperience(character, balance_.cultivation.methodXpPerCombatUse);
    for (const auto& [attributeId, rate] : technique->attributeXpPerHour)
        character.attributeCreationXp[attributeId] += rate;
    return result;
}

TechniqueMasteryGain TechniqueProgressionEngine::awardTraining(core::Character& character,
                                                               const std::string& techniqueId,
                                                               double hours) {
    const auto* technique = data_.technique(techniqueId);
    if (!technique) {
        TechniqueMasteryGain result;
        result.message = "Unknown technique: " + techniqueId + ".";
        return result;
    }
    if (!std::isfinite(hours) || hours <= 0.0) {
        TechniqueMasteryGain result;
        result.techniqueName = technique->name;
        result.message = "Choose a positive training duration.";
        return result;
    }
    auto result = awardExperience(character, *technique,
        balance_.technique.masteryXpPerTrainingHour * hours);
    for (const auto& [attributeId, rate] : technique->attributeXpPerHour)
        character.attributeCreationXp[attributeId] += rate * hours;
    return result;
}

TechniqueMasteryGain TechniqueProgressionEngine::awardExperience(
    core::Character& character, const registry::TechniqueDefinition& technique, double experience) {
    TechniqueMasteryGain result;
    result.techniqueName = technique.name;
    auto& state = ensureState(character, technique);
    result.previousLevel = state.masteryLevel;
    result.previousRank = state.rank;

    double gained = std::max(0.0, std::isfinite(experience) ? experience : 0.0);
    gained *= learningInsightFactor(balance_, character);
    if (state.flawed)
        gained *= std::clamp(1.0 - 0.30 * std::clamp(state.flawSeverity, 0.0, 1.0), 0.05, 1.0);
    result.experienceGained = gained;
    state.masteryExperience += gained;

    const int maxLevel = std::max(0, technique.maxLevel);
    while (state.masteryLevel < maxLevel) {
        const double threshold = experienceToNextLevel(character, state, maxLevel);
        if (threshold <= 0.0 || state.masteryExperience < threshold) break;
        state.masteryExperience -= threshold;
        ++state.masteryLevel;
        result.leveled = true;
    }
    if (state.masteryLevel >= maxLevel && state.rank < balance_.technique.maxRankFromUse) {
        ++state.rank;
        result.ranked = true;
        state.masteryExperience = 0.0;
    }

    result.level = state.masteryLevel;
    result.rank = state.rank;
    result.success = true;
    std::ostringstream message;
    message << technique.name << " mastery +" << fixed(gained) << " XP";
    if (result.leveled) message << "; level " << state.masteryLevel;
    if (result.ranked) message << "; rank " << state.rank;
    if (!result.leveled && !result.ranked) {
        const double next = experienceToNextLevel(character, state, maxLevel);
        if (next > 0.0)
            message << " (" << fixed(state.masteryExperience) << "/" << fixed(next) << ")";
        else
            message << " (maximum mastery)";
    }
    message << ".";
    result.message = message.str();
    return result;
}

} // namespace terra::systems
