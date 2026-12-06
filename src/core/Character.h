#pragma once

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>
#include "core/Anatomy.h"
#include "core/Ancestry.h"
#include "core/Cultivation.h"
#include "core/Injury.h"
#include "core/Inventory.h"
#include "core/Needs.h"
#include "core/Society.h"

namespace terra::core {

struct AttributeState {
    std::string id;
    std::string name;
    double value{};
    std::string potentialGrade;
    double experience{};
};

// Breakthrough gains tied to a cultivation method only count while that method is active.
using MethodAttributeValues = std::unordered_map<std::string, std::unordered_map<std::string, double>>;

// Per-character technique progress. The definition supplies the base rank and
// maximum mastery level; this state tracks learned mastery and rank evolution.
struct TechniqueMasteryState {
    std::string techniqueId;
    int rank{1};
    int masteryLevel{0};
    double masteryExperience{0.0};
    bool flawed{false};
    double flawSeverity{0.0};
    // Rank at which the technique was learned (reserved for observed learning).
    int sourceRank{1};
};

// Character-local technique created or derived through the creation system.
// Mirrors the registry technique fields the engines need.
struct CustomTechniqueState {
    std::string id;
    std::string name;
    std::string role{"offense"};
    std::string description;
    std::string elementId;
    std::string combatStyleId;
    int requiredStyleLevel{0};
    double qiCost{0.0};
    double staminaCost{0.0};
    double speed{1.0};
    double physicalDamage{0.0};
    double soulDamage{0.0};
    double physicalDefense{0.0};
    double soulDefense{0.0};
    int rank{1};
    int maxLevel{10};
    std::unordered_map<std::string, double> attributeXpPerHour;
    std::vector<std::string> combatAnatomyNodes;
    std::string derivedFromId;
};

struct AffinityState {
    std::string elementId;
    std::string grade;
    double currentValue{};
    double experience{};
    double learningSpeed{1.0};
    double resistance{1.0};
    double comprehension{1.0};
};

struct SpiritualRootState {
    std::string grade;
    double currentValue{};
    bool neutral{true};
    std::vector<std::string> elementalLeanings;
};

struct CombatStyleState {
    std::string styleId;
    double experience{0.0};
    int level{0};
    int trainingHours{0};
};

struct Character {
    std::string name{"New Cultivator"};
    std::string raceId;
    std::string raceName;
    std::string subraceId;
    std::string subraceName;
    std::string backgroundId;
    std::string backgroundName;
    std::string history;
    std::string familyId;
    std::string lifeStage{"adult"};
    int age{18};
    int elapsedDaysInYear{0};
    int lifespanYears{80};
    int maximumLifespan{80};
    int rerollsRemaining{3};
    int spiritStones{0};
    int goldCoins{0};
    NeedsState needs;
    double movementMultiplier{1.0};
    std::unordered_map<std::string, AttributeState> attributes;
    MethodAttributeValues cultivationMethodAttributeValues;
    std::unordered_map<std::string, AffinityState> affinities;
    SpiritualRootState spiritualRoot;
    CultivationState cultivation;
    Inventory inventory;
    AnatomyState anatomy;
    AncestryState ancestry;
    SocialProfile society;
    std::vector<std::string> learnedCombatSkills;
    std::unordered_map<std::string, TechniqueMasteryState> techniqueMastery;
    std::unordered_map<std::string, CombatStyleState> combatStyles;
    // Technique-creation meters keyed by attribute id / element id.
    std::unordered_map<std::string, double> attributeCreationXp;
    std::unordered_map<std::string, double> affinityCreationXp;
    std::vector<CustomTechniqueState> customTechniques;
    int rootMutationCount{0};
    std::vector<Injury> injuries;
    std::vector<std::string> rememberedKnowledge;
};

inline double effectiveAttributeValue(const Character& character, const std::string& attributeId) {
    const auto base = character.attributes.find(attributeId);
    double value = base == character.attributes.end() ? 0.0 : base->second.value;
    for (const auto& method : character.cultivation.methods) {
        if (!method.activelyCultivated) continue;
        const auto methodValues = character.cultivationMethodAttributeValues.find(method.id);
        if (methodValues == character.cultivationMethodAttributeValues.end()) continue;
        const auto contribution = methodValues->second.find(attributeId);
        if (contribution != methodValues->second.end()) value += contribution->second;
        break;
    }
    return value * std::clamp(character.needs.conditionAttributeMultiplier, 0.05, 1.0);
}

} // namespace terra::core
