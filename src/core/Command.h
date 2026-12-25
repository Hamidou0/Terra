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
    LearnMethod,
    CreateTechnique,
    DeriveTechnique,
    WriteTechniqueManual,
    TravelToLocation,
    TendHive,
    FarmAction,
    EnterTournament,
    AcceptQuest,
    TurnInQuest,
    SetDeckTechnique,
    ObserveTechnique,
    CreateMethod,
    BuyProperty,
    BuildFacility,
    UpgradeFacility,
    UpgradeQiArray,
    ToggleQiArray,
    DepositItem,
    WithdrawItem,
    Discover,
    AppraiseTarget,
    BreakthroughChoice,
    StudyAffinity,
    BeginActivity,
    AdvanceActivity,
    StopActivity,
    AcceptJob,
    BeginShift,
    QuitJob,
    TreatInjury,
    TreatAilment,
    ClinicTreat,
    MarryNpc,
    WriteWill,
    AttackNpc,
    BuyNpcItem,
    ToggleAffiliationConcealment,
    ApplyOrganization,
    DoOrganizationTask,
    BuyOrganizationStock,
    ShareMeal,
    FamilyDinner,
    LendCoin,
    TavernGame,
    FestivalStall,
    ClaimLetterEnclosure,
    ListenRumors,
    UseTeleportFormation,
    TurnBackTransit,
    CampTransit,
    ForageTransit,
    HireNpc,
    AskFavor,
    Eat,
    BuyItem,
    SellItem,
    TavernMeal,
    TavernLodge,
    ExchangeGoldForSpiritStones,
    ExchangeSpiritStonesForGold,
    ConvertStones,
    TravelToTown,
    MasterAdjustQi,
    CraftItem,
    AppraiseItem,
    RenameItem,
    SaveCraftCheckpoint,
    RestoreCraftCheckpoint,
    TakeLoot,
    TakeAllLoot,
    LeaveLoot,
    MoveToLoot,
    DiscoverSiteBySearch,
    UseTreasureMap,
    EnterHiddenSite,
    SiteRoomAction,
    SiteDeeper,
    RetreatSite,
    RentProperty,
    TendGarden,
    LookForTarget,
    LeaveLocation,
    RoadWait,
    RoadAmbush,
    ClaimBounty,
    RestAtWaystation,
    BuyWaystationSupply,
    StableMount,
    PlaceTrap,
    RemoveTrap,
    FieldRepair,
    CookRecipe,
    HomeMeal,
    EnterProperty,
    LeaveProperty,
    PlantHomeCrop,
    HarvestHomeCrop,
    HireHouseStaff,
    SetHouseBudget,
    BuyLivestock,
    TendPen,
    CullAnimal,
    JoinFestival,
    RefineTechnique,
    OpenShop,
    StockShop,
    SetShopPrice,
    SetStallSupply,
    OrganizationIntrigue,
    Ascend,
    WalkInTown,
    EnterBuilding,
    LeaveBuilding,
    WalkWorld,
    EnterWorldCell,
    ChangeLocalLayer,
    LeaveLocalArea,
    ScavengeLocal,
    WalkLocal,
    MoveToRoom,
    OpenDoor,
    PickContainer,
    HideInRoom,
    SurrenderToGuards,
    Save,
    Load,
    UseConsumable,
    HarvestBlood
};

enum class FarmActionType {
    None,
    Plow,
    Plant,
    Water,
    Fertilize,
    Tend,
    Harvest,
    Clear
};

struct Command {
    CommandType type{CommandType::AdvanceDay};
    std::string targetId;
    // NPC or other actor providing a service (for example appraisal).
    std::string actorId;
    std::string locationId;
    std::string buildingId;
    // Town-map destination cell (WalkInTown).
    int gridX{-1};
    int gridY{-1};
    // Hazard-aware auto-path toggle (WalkWorld / WalkLocal). True weighs
    // hazardous cells so safe detours are preferred; false uses unweighted
    // shortest path. Hazard destinations remain reachable either way.
    bool avoidHazards{true};
    // Farm action payload. Cell indices are linear (y * width + x).
    FarmActionType farmAction{FarmActionType::None};
    std::vector<int> farmCellIndices;
    double amount{1.0};
    ActivityKind activityKind{ActivityKind::None};
    // Crafting command payload.
    std::string craftingDomain{"alchemy"};
    bool freeCraft{false};
    std::string customName;
    // Technique creation/derivation allocation payload.
    double specPhysical{0.0};
    double specSoul{0.0};
    double specPhysicalDefense{0.0};
    double specSoulDefense{0.0};
    double specSpeed{1.0};
    double specQiCost{0.0};
    double specStaminaCost{0.0};
    std::string specElementId;
    std::string specStyleId;
    std::string derivedFromId;
    // Breakthrough mini-encounter choice: cautious, push, withdraw.
    std::string encounterChoice;
    // Discovery/appraisal target kind: npc, item, location, method, technique.
    std::string discoverTargetKind;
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
