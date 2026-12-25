#pragma once

#include <algorithm>
#include <cmath>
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
// Localized blood loss and toxin loads (blood/toxin plan v56). Blood health
// itself lives on the `blood` anatomy node; these maps track per-part sources.
struct BloodState {
    std::unordered_map<std::string, double> bloodLossByPart;
    std::unordered_map<std::string, std::unordered_map<std::string, double>> toxinsByPart;
    double totalToxicity() const {
        double total = 0.0;
        for (const auto& [part, loads] : toxinsByPart)
            for (const auto& [type, amount] : loads) total += amount;
        return total;
    }
    double totalBleed() const {
        double total = 0.0;
        for (const auto& [part, amount] : bloodLossByPart) total += amount;
        return total;
    }
};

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
    bool flawRevealed{false};
    // Rank at which the technique was learned (reserved for observed learning).
    int sourceRank{1};
};

// CustomTechniqueState is defined in Inventory.h (written manuals embed it).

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

// Spendable Divine Sense resource. Maximum is derived from the divine_sense
// attribute and realm rank (see NeedsEngine); the pool regenerates over time,
// faster while sleeping or meditating.
struct DivineSenseState {
    double current{10.0};
    double maximum{10.0};
};

struct CombatStyleState {
    std::string styleId;
    double experience{0.0};
    int level{0};
    int trainingHours{0};
};

struct BuffState {
    std::string id;
    std::string name;
    double hoursRemaining{0.0};
    double cultivationMultiplier{1.0};
    double sleepRecoveryBonus{0.0};
    double hungerRateMultiplier{1.0};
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
    int fame{0};
    int notoriety{0};
    NeedsState needs;
    double movementMultiplier{1.0};
    std::unordered_map<std::string, AttributeState> attributes;
    MethodAttributeValues cultivationMethodAttributeValues;
    std::unordered_map<std::string, AffinityState> affinities;
    // Explicit Law/Edict comprehension tracks (element id -> 0-100), required
    // by transcendent realms. Grows via method-aligned passive cultivation
    // and tribulation endurance.
    std::unordered_map<std::string, double> lawComprehension;
    // Environment mastery gained by practising in matching biomes. Keys are
    // verdant, tidal, geomantic, cavern, volcanic, celestial, dream, umbral.
    std::unordered_map<std::string, double> environmentAttunements;
    SpiritualRootState spiritualRoot;
    CultivationState cultivation;
    Inventory inventory;
    AnatomyState anatomy;
    AncestryState ancestry;
    SocialProfile society;
    std::vector<std::string> learnedCombatSkills;
    // Persisted travel-mode selection (running/flying/movement art id).
    std::string selectedTravelSkillId;
    std::unordered_map<std::string, TechniqueMasteryState> techniqueMastery;
    std::unordered_map<std::string, CombatStyleState> combatStyles;
    // Technique-creation meters keyed by attribute id / element id.
    std::unordered_map<std::string, double> attributeCreationXp;
    std::unordered_map<std::string, double> affinityCreationXp;
    std::vector<CustomTechniqueState> customTechniques;
    int rootMutationCount{0};
    // Family (Phase F): spouse NPC id, born child NPC ids, will allocations
    // (heir persistent id -> percent of the estate).
    std::string spouseId;
    // Utility-skill proficiency XP by skill id (Phase H).
    std::unordered_map<std::string, double> utilityProficiency;
    std::vector<std::string> childIds;
    std::unordered_map<std::string, int> willPercent;
    DivineSenseState divineSense;
    // Persistent out-of-combat Physical Stamina. Negative means untouched
    // (treated as full); regenerated by the world clock.
    double currentPhysicalStamina{-1.0};
    std::vector<Injury> injuries;
    std::vector<Ailment> ailments;
    std::vector<std::string> rememberedKnowledge;
    std::vector<BuffState> activeBuffs;
    double cookingExperience{0.0};
    // Completed ascension cycles (post-Dao-Ancestor prestige). Each grants a
    // permanent cultivation bonus that survives the realm reset.
    int legacyCount{0};
    // Blood/toxin v56 state + per-character permanent medicine ledger.
    BloodState bloodState;
    std::unordered_map<std::string, double> medicineContribution;
    // Fractional out-of-combat blood-tick carry (hours), so partial
    // 10-minute quanta accumulate instead of double-ticking.
    double bloodTickCarryHours{0.0};
    bool bloodHarvested{false};
};

// Single modifier pipeline (plan §3.2/§4/§5.3): needs x aging (physical
// attributes only) x blood (all attributes), applied exactly once. Defaults
// mirror data/balance.json `aging`/`blood` sections; systems with a
// BalanceConfig construct matching params via CharacterModifiers.
struct CharacterModifierParams {
    double agingStartFraction{0.5};
    double agingMaxPenalty{0.35};
    double agingExponent{1.5};
    double bloodNoDebuffAbove{0.95};
    double bloodModerateThreshold{0.40};
    double bloodDeathThreshold{0.20};
    double bloodModerateMaxPenalty{0.35};
    double bloodGreatMaxPenalty{0.60};
};

inline bool isAgingPhysicalAttribute(const std::string& id) {
    return id == "strength" || id == "dexterity" || id == "constitution" ||
        id == "physical_stamina";
}

inline double agingPhysicalFactor(const Character& character,
                                  const CharacterModifierParams& params) {
    const double lifespan = std::max(1, character.maximumLifespan);
    const double ratio = std::clamp(
        static_cast<double>(character.age) / static_cast<double>(lifespan), 0.0, 1.0);
    const double start = std::clamp(params.agingStartFraction, 0.0, 0.99);
    if (ratio <= start) return 1.0;
    const double t = std::clamp((ratio - start) / (1.0 - start), 0.0, 1.0);
    const double penalty = std::clamp(params.agingMaxPenalty, 0.0, 1.0) *
        std::pow(t, std::max(0.0, params.agingExponent));
    return std::clamp(1.0 - penalty, 0.0, 1.0);
}

inline double bloodFactorFromPercent(double percent,
                                     const CharacterModifierParams& params) {
    const double p = std::clamp(percent, 0.0, 1.0);
    const double noDebuff = std::clamp(params.bloodNoDebuffAbove, 0.0, 1.0);
    const double moderate = std::clamp(params.bloodModerateThreshold, 0.0, noDebuff);
    const double death = std::clamp(params.bloodDeathThreshold, 0.0, moderate);
    if (p >= noDebuff) return 1.0;
    if (p >= moderate) {
        const double t = noDebuff > moderate
            ? (noDebuff - p) / (noDebuff - moderate) : 0.0;
        return std::clamp(1.0 - std::clamp(params.bloodModerateMaxPenalty, 0.0, 1.0) * t,
                          0.0, 1.0);
    }
    const double t = moderate > death
        ? (moderate - p) / std::max(1.0e-9, moderate - death) : 1.0;
    const double moderatePenalty = std::clamp(params.bloodModerateMaxPenalty, 0.0, 1.0);
    const double greatPenalty = std::max(moderatePenalty,
        std::clamp(params.bloodGreatMaxPenalty, 0.0, 1.0));
    return std::clamp(1.0 - (moderatePenalty + (greatPenalty - moderatePenalty) *
        std::clamp(t, 0.0, 1.0)), 0.0, 1.0);
}

inline double bloodAttributeFactor(const Character& character,
                                   const CharacterModifierParams& params) {
    return bloodFactorFromPercent(character.anatomy.bloodPercent(), params);
}

// Needs x aging(physical only) x blood(all). The ONE application point for
// stored/presentation attribute paths.
inline double attributeModifierFactor(const Character& character,
                                      const std::string& attributeId,
                                      const CharacterModifierParams& params) {
    double factor = std::clamp(character.needs.conditionAttributeMultiplier, 0.05, 1.0);
    if (isAgingPhysicalAttribute(attributeId))
        factor *= agingPhysicalFactor(character, params);
    factor *= bloodAttributeFactor(character, params);
    return factor;
}

inline double effectiveAttributeValue(const Character& character, const std::string& attributeId) {
    const auto base = character.attributes.find(attributeId);
    double value = base == character.attributes.end() ? 0.0 : base->second.value;
    // Global physical attributes are presentation-only means of anatomy-part
    // outputs (plan v4 §3.1); gameplay should query weighted part outputs.
    if (!character.anatomy.nodes.empty()) {
        const double presented = character.anatomy.presentationAttribute(attributeId);
        if (presented >= 0.0) value = presented;
    }
    for (const auto& method : character.cultivation.methods) {
        if (!method.activelyCultivated) continue;
        const auto methodValues = character.cultivationMethodAttributeValues.find(method.id);
        if (methodValues == character.cultivationMethodAttributeValues.end()) continue;
        const auto contribution = methodValues->second.find(attributeId);
        if (contribution != methodValues->second.end()) value += contribution->second;
        break;
    }
    return value * attributeModifierFactor(character, attributeId, CharacterModifierParams{});
}

} // namespace terra::core
