#include "CombatStyleEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {
double clampMultiplier(double value) {
    return std::max(0.0, value);
}
}

CombatStyleEngine::CombatStyleEngine(const registry::GameDataRegistry& data,
                                     const registry::ItemRegistry& items,
                                     const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance) {}

const registry::CombatStyleDefinition* CombatStyleEngine::style(const std::string& styleId) const {
    return data_.combatStyle(styleId);
}

const core::ItemDefinition* CombatStyleEngine::equippedMainHand(
        const core::Character& character) const {
    const auto slot = character.inventory.equipmentSlots.find("main_hand");
    if (slot == character.inventory.equipmentSlots.end() || slot->second.empty()) return nullptr;
    const auto direct = items_.items().find(slot->second);
    if (direct != items_.items().end()) return &direct->second;
    for (const auto& stack : character.inventory.stacks) {
        if (stack.instanceId != slot->second && stack.itemId != slot->second) continue;
        const auto item = items_.items().find(stack.itemId);
        if (item != items_.items().end()) return &item->second;
    }
    return nullptr;
}

int CombatStyleEngine::levelForExperience(const registry::CombatStyleDefinition& style,
                                          double experience) const {
    int level = 0;
    for (const auto& entry : style.levels) {
        if (experience + 1.0e-9 >= entry.experienceRequired)
            level = std::max(level, entry.level);
    }
    return level;
}

int CombatStyleEngine::levelFor(const core::Character& character,
                                const std::string& styleId) const {
    const auto found = character.combatStyles.find(styleId);
    if (found != character.combatStyles.end()) {
        const auto* definition = style(styleId);
        if (definition)
            return std::max(found->second.level,
                levelForExperience(*definition, found->second.experience));
        return found->second.level;
    }
    return 0;
}

double CombatStyleEngine::experienceFor(const core::Character& character,
                                        const std::string& styleId) const {
    const auto found = character.combatStyles.find(styleId);
    return found == character.combatStyles.end() ? 0.0 : found->second.experience;
}

const registry::CombatStyleLevelDefinition* CombatStyleEngine::levelEntry(
        const registry::CombatStyleDefinition& style, int level) const {
    for (const auto& entry : style.levels)
        if (entry.level == level) return &entry;
    return nullptr;
}

double CombatStyleEngine::experienceToNextLevel(
        const core::Character& character,
        const registry::CombatStyleDefinition& style) const {
    const int level = levelFor(character, style.id);
    for (const auto& entry : style.levels) {
        if (entry.level <= level) continue;
        return std::max(0.0, entry.experienceRequired - experienceFor(character, style.id));
    }
    return 0.0;
}

core::CombatStyleState& CombatStyleEngine::ensureState(core::Character& character,
                                                       const std::string& styleId) const {
    auto& state = character.combatStyles[styleId];
    state.styleId = styleId;
    return state;
}

CombatStyleGain CombatStyleEngine::applyExperience(core::Character& character,
                                                   const registry::CombatStyleDefinition& style,
                                                   double experience, int trainerCap) {
    CombatStyleGain gain;
    if (!std::isfinite(experience) || experience <= 0.0) {
        gain.message = "No style experience was gained.";
        return gain;
    }
    auto& state = ensureState(character, style.id);
    const int previousLevel = std::max(state.level,
        levelForExperience(style, state.experience));
    gain.previousLevel = previousLevel;
    gain.level = previousLevel;
    if (trainerCap > 0 && previousLevel >= trainerCap) {
        gain.atTrainerCap = true;
        gain.level = previousLevel;
        gain.message = "This instructor cannot take you further in " + style.name + ".";
        return gain;
    }

    state.experience = std::max(0.0, state.experience + experience);
    int newLevel = levelForExperience(style, state.experience);
    if (trainerCap > 0 && newLevel > trainerCap) {
        newLevel = trainerCap;
        if (const auto* capEntry = levelEntry(style, trainerCap + 1)) {
            state.experience = std::min(state.experience,
                capEntry->experienceRequired * (1.0 - 1.0e-6));
        }
    }
    state.level = newLevel;
    ++state.trainingHours;
    gain.experienceGained = experience;
    gain.level = newLevel;
    gain.leveled = newLevel > previousLevel;
    gain.success = true;
    gain.atTrainerCap = trainerCap > 0 && newLevel >= trainerCap;
    for (const auto& unlock : style.unlocks) {
        if (unlock.level <= previousLevel || unlock.level > newLevel) continue;
        gain.unlockedTechniques.push_back(unlock.techniqueId);
    }
    if (!gain.leveled) {
        gain.message = style.name + " +" + std::to_string(static_cast<int>(std::lround(experience))) +
            " XP.";
    } else {
        gain.message = style.name + " advanced to rank " + std::to_string(newLevel) + ".";
        if (!gain.unlockedTechniques.empty()) {
            gain.message += " Unlocked:";
            for (const auto& techniqueId : gain.unlockedTechniques) {
                const auto* technique = data_.technique(techniqueId);
                gain.message += " " + (technique ? technique->name : techniqueId);
            }
        }
    }
    if (gain.atTrainerCap)
        gain.message += " This instructor has taught you all they can for now.";
    return gain;
}

CombatStyleGain CombatStyleEngine::train(core::Character& character,
                                         const std::string& styleId, double hours,
                                         int trainerCap) {
    const auto* definition = style(styleId);
    if (!definition) {
        CombatStyleGain gain;
        gain.message = "Unknown combat style: " + styleId + ".";
        return gain;
    }
    const double insight = core::effectiveAttributeValue(character, "insight");
    const double rate = balance_.combatStyle.trainingXpBasePerHour *
        (1.0 + std::max(0.0, insight) * balance_.combatStyle.trainingInsightScale);
    return applyExperience(character, *definition, rate * hours, trainerCap);
}

CombatStyleGain CombatStyleEngine::awardSparring(core::Character& character,
                                                 const std::string& styleId,
                                                 double experience, int trainerCap) {
    const auto* definition = style(styleId);
    if (!definition) {
        CombatStyleGain gain;
        gain.message = "Unknown combat style: " + styleId + ".";
        return gain;
    }
    return applyExperience(character, *definition, experience, trainerCap);
}

std::string CombatStyleEngine::styleForTechnique(
        const core::Character& character,
        const registry::TechniqueDefinition& technique) const {
    if (!technique.combatStyleId.empty()) return technique.combatStyleId;
    if (const auto* item = equippedMainHand(character)) {
        if (!item->combatStyleId.empty()) return item->combatStyleId;
    }
    if (data_.combatStyle("bare_fist")) return "bare_fist";
    return {};
}

core::CombatSkill CombatStyleEngine::apply(const core::Character& character,
                                           const registry::TechniqueDefinition& technique,
                                           core::CombatSkill skill) const {
    const auto styleId = styleForTechnique(character, technique);
    if (styleId.empty()) return skill;
    const auto* definition = style(styleId);
    if (!definition) return skill;

    bool applicable = false;
    if (definition->category == "unarmed") {
        applicable = equippedMainHand(character) == nullptr;
    } else if (definition->category == "weapon") {
        const auto* item = equippedMainHand(character);
        applicable = item && item->combatStyleId == definition->id;
    } else if (definition->category == "elemental") {
        applicable = !definition->elementId.empty() &&
            technique.elementId == definition->elementId;
    } else if (definition->category == "blood") {
        const auto* item = equippedMainHand(character);
        applicable = item == nullptr || item->combatStyleId == definition->id;
    }
    if (!applicable) return skill;

    const int level = levelFor(character, styleId);
    skill.combatStyleId = styleId;
    if (level <= 0) return skill;
    const auto& bonus = definition->bonusPerLevel;
    const double levelValue = static_cast<double>(level);
    skill.physicalDamage *= 1.0 + bonus.damage * levelValue;
    skill.soulDamage *= 1.0 + bonus.damage * levelValue;
    skill.physicalDefense *= 1.0 + bonus.physicalDefense * levelValue;
    skill.soulDefense *= 1.0 + bonus.soulDefense * levelValue;
    skill.speed *= 1.0 + bonus.speed * levelValue;
    skill.staminaCost = clampMultiplier(skill.staminaCost *
        (1.0 - bonus.staminaCostReduction * levelValue));
    skill.qiCost = clampMultiplier(skill.qiCost *
        (1.0 - bonus.qiCostReduction * levelValue));
    return skill;
}

bool CombatStyleEngine::canLearnTechnique(const core::Character& character,
                                          const registry::TechniqueDefinition& technique,
                                          std::string& reason) const {
    if (technique.requiredStyleLevel <= 0) return true;
    const auto* definition = style(technique.combatStyleId);
    if (!definition) {
        reason = "That technique has no valid combat style.";
        return false;
    }
    const int level = levelFor(character, definition->id);
    if (level < technique.requiredStyleLevel) {
        reason = definition->name + " rank " + std::to_string(technique.requiredStyleLevel) +
            " is required (current rank " + std::to_string(level) + ").";
        return false;
    }
    return true;
}

std::vector<std::string> CombatStyleEngine::unlockedTechniques(
        const registry::CombatStyleDefinition& style, int level) const {
    std::vector<std::string> result;
    for (const auto& unlock : style.unlocks)
        if (unlock.level <= level) result.push_back(unlock.techniqueId);
    return result;
}

} // namespace terra::systems
