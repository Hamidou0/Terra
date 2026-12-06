#pragma once

#include "core/Activity.h"
#include "core/Crafting.h"

#include <string>
#include <vector>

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
    LearnCombatTechnique,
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
    ExchangeGoldForSpiritStones,
    ExchangeSpiritStonesForGold,
    TravelToTown,
    MasterAdjustQi,
    CraftItem,
    AppraiseItem,
    RenameItem,
    SaveCraftCheckpoint,
    RestoreCraftCheckpoint,
    Save,
    Load
};

struct Command {
    CommandType type{CommandType::AdvanceDay};
    std::string targetId;
    // NPC or other actor providing a service (for example appraisal).
    std::string actorId;
    std::string locationId;
    std::string buildingId;
    double amount{1.0};
    ActivityKind activityKind{ActivityKind::None};
    // Crafting command payload.
    std::string craftingDomain{"alchemy"};
    bool freeCraft{false};
    std::string customName;
    std::vector<MaterialLot> materials;
    std::vector<std::string> operations;
    std::vector<double> operationAmounts;
    ExecutionScores craftingScores;
};

struct CommandResult {
    bool success{false};
    std::string message;
};

} // namespace terra::core
