#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::core {

struct CultivationMethodState {
    std::string id;
    std::string name;
    int masteryRank{0}; // 0=unlearned, 1=Novice, 2=Initiate, 3=Master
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
    double currentQi{0.0};
    double maximumQi{1.0};
    double qiExperience{0.0};
    double qiRecoveryPerDay{0.0};
    double breakthroughProgress{0.0};
    // Cost paid for the most recent successful transition; the next cost is
    // derived from this by the destination transition's multiplier.
    double lastBreakthroughQiCost{0.0};
    // Persistent accumulated difficulty penalty (0-100).
    double breakthroughDifficulty{0.0};
    // Difficulty reduction from pills/treasures, consumed by the next attempt.
    double pendingBreakthroughReduction{0.0};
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
