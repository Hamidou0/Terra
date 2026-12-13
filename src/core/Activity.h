#pragma once

#include "core/Economy.h"

#include <string>

namespace terra::core {

enum class ActivityKind {
    None,
    Meditation,
    TechniqueTraining,
    AffinityStudy,
    MaterialStudy,
    CombatStyleTraining,
    Activity,
    Gather,
    Wait,
    Sleep,
    // Internal clock kind for over-road travel (Phase O); never a
    // player-started activity.
    Travel
};

struct ActivityState {
    bool active{false};
    ActivityKind kind{ActivityKind::None};
    std::string targetId;
    int totalHours{0};
    int completedHours{0};
    // Location-bound activities remember where they were started so a repeat
    // action cannot bypass the relevant building or NPC.
    std::string locationId;
    std::string buildingId;
    std::string actorId;
    // Maximum style level the current instructor can teach (0 = no cap).
    int trainingCap{0};
    Currency trainingCurrency{Currency::Gold};
    int trainingCostPerHour{0};
    // Facility/grounds multiplier applied to practice gains for this run.
    double trainingXpMultiplier{1.0};
    // Work-based jobs use requiredWork/completedWork instead of a fixed shift
    // length. One clock hour contributes the character's job efficiency.
    bool workBased{false};
    double requiredWork{0.0};
    double completedWork{0.0};
    double lastWorkEfficiency{1.0};
    // Contract shift: fixed clock hours, salary paid at completion/leave.
    bool contractShift{false};
    std::string contractJobId;
    int contractSalary{0};
    bool contractPaid{false};
    // 1.0 for sheltered rest; the outdoor fraction (one third by default)
    // applies to rough sleep and forced collapse.
    double sleepRecoveryMultiplier{1.0};
    // Job payout bookkeeping.
    bool completionPaid{false};
    int goldPaidThisRun{0};
    int spiritStonesPaidThisRun{0};
    double goldAccumulator{0.0};
    double spiritStoneAccumulator{0.0};
    // Town-pulse pay adjustment captured when the job was started, so a
    // posting's terms do not change mid-shift when the board rotates.
    double payMultiplier{1.0};
    // Fractional progress toward the next whole activity hour (10m ticks).
    double fractionalHours{0.0};
    // Fractional gather yield carried between hours, plus today's depletion.
    double gatherAccumulator{0.0};
    double gatherDepletionFactor{1.0};
    double gatherYieldMultiplier{1.0};
    int hiveLevel{1};
    std::string lastMessage;
};

inline const char* activityKindId(ActivityKind kind) {
    switch (kind) {
    case ActivityKind::Meditation: return "meditation";
    case ActivityKind::TechniqueTraining: return "technique_training";
    case ActivityKind::AffinityStudy: return "affinity_study";
    case ActivityKind::MaterialStudy: return "material_study";
    case ActivityKind::CombatStyleTraining: return "combat_style_training";
    case ActivityKind::Activity: return "activity";
    case ActivityKind::Gather: return "gather";
    case ActivityKind::Wait: return "wait";
    case ActivityKind::Sleep: return "sleep";
    case ActivityKind::Travel: return "travel";
    case ActivityKind::None: break;
    }
    return "none";
}

inline ActivityKind activityKindFromId(const std::string& id) {
    if (id == "meditation") return ActivityKind::Meditation;
    if (id == "technique_training") return ActivityKind::TechniqueTraining;
    if (id == "affinity_study") return ActivityKind::AffinityStudy;
    if (id == "material_study") return ActivityKind::MaterialStudy;
    if (id == "combat_style_training") return ActivityKind::CombatStyleTraining;
    if (id == "activity") return ActivityKind::Activity;
    if (id == "gather") return ActivityKind::Gather;
    if (id == "wait") return ActivityKind::Wait;
    if (id == "sleep") return ActivityKind::Sleep;
    if (id == "travel") return ActivityKind::Travel;
    return ActivityKind::None;
}

} // namespace terra::core
