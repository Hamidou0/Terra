#pragma once

#include <string>
#include <unordered_map>

namespace terra::core {

enum class OutlierTier { None, Small, Big, Heavenly };

struct ParentRecord {
    std::string name;
    std::string raceId;
    std::string raceName;
    std::string subraceId;
    std::string subraceName;
};

struct ParentProfile {
    ParentRecord record;
    std::unordered_map<std::string, std::string> attributeGrades;
    std::string spiritualRootGrade;
};

struct AncestryState {
    ParentRecord mother;
    ParentRecord father;
    std::string dominantRaceId;
    std::string dominantRaceName;
    std::string dominantSubraceId;
    std::string dominantSubraceName;
    bool mixedAncestry{false};
    bool parentRoll{false};
    // Which parent supplied the range for each inherited attribute.
    std::unordered_map<std::string, std::string> traitSources;
    OutlierTier outlierTier{OutlierTier::None};
    std::string summary;
};

inline const char* outlierTierName(OutlierTier tier) {
    switch (tier) {
        case OutlierTier::Small: return "Small outlier";
        case OutlierTier::Big: return "Great outlier";
        case OutlierTier::Heavenly: return "Heavenly outlier";
        default: return "None";
    }
}

} // namespace terra::core
