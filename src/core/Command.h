#pragma once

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
    MasterAdjustQi,
    Save,
    Load
};

struct Command {
    CommandType type{CommandType::AdvanceDay};
    std::string targetId;
    double amount{1.0};
};

struct CommandResult {
    bool success{false};
    std::string message;
};

} // namespace terra::core
