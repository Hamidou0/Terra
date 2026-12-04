#pragma once

#include "core/Activity.h"

#include <string>

namespace terra::core {

enum class CommandType {
    Meditate,
    AttemptBreakthrough,
    SwitchMethod,
    AdvanceDay,
    StudyManual,
    AddItem,
    RemoveItem,
    UseBreakthroughItem,
    TrainTechnique,
    StudyAffinity,
    BeginActivity,
    AdvanceActivity,
    StopActivity,
    TreatInjury,
    Eat,
    BuyItem,
    SellItem,
    TavernMeal,
    TavernLodge,
    TravelToTown,
    MasterAdjustQi,
    Save,
    Load
};

struct Command {
    CommandType type{CommandType::AdvanceDay};
    std::string targetId;
    std::string locationId;
    std::string buildingId;
    double amount{1.0};
    ActivityKind activityKind{ActivityKind::None};
};

struct CommandResult {
    bool success{false};
    std::string message;
};

} // namespace terra::core
