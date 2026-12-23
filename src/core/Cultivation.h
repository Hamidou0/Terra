#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::core {

struct CultivationMethodState {
    std::string id;
    std::string name;
    int masteryRank{0}; // 0=unlearned, 1=Novice, 2=Initiate, 3=Master
    double methodExperience{0.0};
    // Source quality the method was learned from: Poor..Heavenly ("" = baseline).
    std::string sourceQuality;
    bool flawed{false};
    double flawSeverity{0.0}; // 0..1, meaningful only when flawed
    bool flawRevealed{false};
    // 0 incompatible, 1 straining, 2 stable, 3 compatible.
    int compatibilityTier{2};
    bool revealed{false};
    double lifespanMultiplier{1.0};
    double affinityTrainingMultiplier{1.0};
    double comprehensionMultiplier{1.0};
    bool activelyCultivated{false};
    // Permanent per-character talent roll for this method. 0 means unrolled;
    // saves from older versions are migrated from the method's grade.
    double talentMultiplier{0.0};
    std::unordered_map<std::string, double> attributeGrowthMultipliers;
    double qiCapacityMultiplier{1.0};
    double qiRecoveryMultiplier{1.0};
};

struct CultivationState {
    std::string realmId{"mortal_body_tempering"};
    int realmStage{0};
    // Index of realmId in the realm registry, cached for derived pools
    // (e.g. Divine Sense maximum) that have no registry access.
    int realmRank{0};
    double currentQi{0.0};
    // Base capacity and effective (Meridian-multiplied) capacity are stored
    // separately. maximumQi is the live effective cap used by gameplay/UI.
    double baseMaximumQi{1.0};
    double maximumQi{1.0};
    // Sync metadata used to distinguish external/legacy edits to maximumQi
    // from the last effective value written by Meridian refresh.
    double maximumQiSyncValue{1.0};
    double meridianMultiplier{1.0};
    double qiExperience{0.0};
    double qiRecoveryPerDay{0.0};
    // Qi Recovery affinity profile (grade/value/XP), generated like other
    // affinities and grown through passive recovery over time.
    std::string qiRecoveryGrade{"C"};
    double qiRecoveryValue{5.0};
    double qiRecoveryExperience{0.0};
    double breakthroughProgress{0.0};
    // Cost paid for the most recent successful transition; the next cost is
    // derived from this by the destination transition's multiplier.
    double lastBreakthroughQiCost{0.0};
    // Persistent accumulated difficulty penalty (0-100).
    double breakthroughDifficulty{0.0};
    // Difficulty reduction from pills/treasures, consumed by the next attempt.
    double pendingBreakthroughReduction{0.0};
    // Major-breakthrough mini-encounter: 0 none, 1 Dantian, 2 soul baptism,
    // 3 heart demon. Target ids identify the pending realm/stage entry.
    int breakthroughEncounterPhase{0};
    std::string breakthroughEncounterRealmId;
    std::string breakthroughEncounterStageId;
    double breakthroughEncounterCost{0.0};
    // Turns the character cannot act after a mid-combat realm regression.
    int pendingActionLockTurns{0};
    std::vector<CultivationMethodState> methods;
};

struct CultivationResult {
    bool success{false};
    std::string message;
    double qiGained{0.0};
    double qiPotential{0.0};
    double maximumQiGained{0.0};
};

} // namespace terra::core
