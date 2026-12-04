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
    std::vector<CultivationMethodState> methods;
};

struct CultivationResult {
    bool success{false};
    std::string message;
    double qiGained{0.0};
    double maximumQiGained{0.0};
};

} // namespace terra::core
