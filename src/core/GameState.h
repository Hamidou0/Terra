#pragma once

#include "core/Activity.h"
#include "core/Character.h"
#include "core/Crafting.h"
#include "core/WorldSimulation.h"
#include "core/WorldSystems.h"

#include <cstdint>
#include <unordered_map>
#include <unordered_set>

namespace terra::core {

struct ExchangeState {
    int spiritStonesAvailable{0};
    int goldReserve{0};
    long long lastRestockDay{0};
};

// Daily "town pulse" state for one town: which civic jobs are currently
// posted, their pay adjustments, and the town's active rumor/event.
struct TownPulseState {
    std::vector<std::string> postedJobIds;
    std::unordered_map<std::string, double> jobPayMultipliers;
    long long jobsPostedDay{0};
    // "", "shortage", "bandits", "merchant", "beast", "epidemic", or "festival".
    std::string activeEventKind;
    std::string activeEventMessage;
    long long eventExpiresDay{0};
    int eventSeverity{0};
    int completedGuardShifts{0};
    // clear, rain, storm, or snow for the current day.
    std::string weatherKind{"clear"};
    // Day through which bandit encounters near this town are suppressed
    // after bandit defeats (0 = not suppressed).
    long long banditSuppressedUntilDay{0};
    int pendingBanditBounties{0};
    int pendingBeastBounties{0};
    long long deerSuppressedUntilDay{0};
    std::unordered_map<std::string, long long> preySuppressedUntilDay;
    // City-wide order for the player's capture after a witnessed killing.
    int playerBounty{0};
    long long bountyUntilDay{0};
    // Daily tavern rumor board. Cards are deterministic per town/day.
    struct RumorCard {
        std::string id;
        std::string text;
        std::string kind;
        std::string targetId;
    };
    std::vector<RumorCard> rumorBoard;
    long long rumorBoardDay{-1};
    int rumorListens{0};
    int rumorRoundsBought{0};
};

// A weekly organization project. Projects make inter-organization relations
// causal and give members something to work toward.
struct OrganizationProjectState {
    std::string projectId;
    std::string title;
    std::string kind;
    long long startedDay{0};
    long long expiresDay{0};
    double progress{0.0};
    double target{20.0};
    double effectMagnitude{1.0};
    std::string effectKind;
    bool playerEligible{true};
    std::string outcome; // pending, success, failed
};

struct OrganizationWorldState {
    OrganizationProjectState project;
    long long lastProjectDay{-1000000};
    std::unordered_map<std::string, double> influenceByTown;
    std::string patronNpcId;
    std::string internalRivalNpcId;
    double publicStanding{50.0};
    // role id -> NPC persistent id
    std::unordered_map<std::string, std::string> roleHolders;
    // Internal politics (v55): patron/rival influence scores, stability, and
    // the last power shift/political event for UI and chronicle continuity.
    double patronInfluence{0.0};
    double rivalInfluence{0.0};
    double politicalStability{50.0};
    long long lastPowerShiftDay{-1000000};
    std::string lastPoliticalEvent;
};

// Witnesses scattering from a killing, awaiting pursuit. Caught witnesses can
// be intimidated into silence; escapees raise the bounty.
struct WitnessPursuitState {
    bool active{false};
    std::string townId;
    long long day{0};
    std::vector<std::string> fleeingNpcIds;
};

enum class FarmStage {
    Untilled,
    Tilled,
    Seeded,
    Sprout,
    Growing,
    Ripening,
    Ready,
    Stubble,
    Dead
};

struct FarmCellState {
    FarmStage stage{FarmStage::Untilled};
    std::string cropItemId;
    std::string seedItemId;
    long long plantedDay{0};
    long long lastWateredDay{-1};
    long long lastTendedDay{-1};
    // Growth fraction, 0..1. Stage transitions are derived from this.
    double growth{0.0};
    double fertility{55.0}; // 0..100
    double moisture{50.0};  // 0..100
    double weeds{0.0};      // 0..100
    double pests{0.0};      // 0..100
    int tendCount{0};
    int neglectDays{0};
};

struct FarmState {
    std::string townId;
    int width{6};
    int height{4};
    std::vector<FarmCellState> cells;

    const FarmCellState* cell(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
    FarmCellState* cell(int x, int y) {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
};

struct QuestState {
    // 1 active, 2 completed.
    int stage{1};
    std::unordered_map<int, int> progress;
    long long acceptedDay{0};
};

struct PenAnimalState {
    std::string speciesId;
    long long acquiredDay{0};
    int growthDays{0};
    long long fedThroughDay{-1};
    long long nextProduceDay{0};
    long long nextBreedDay{0};
};

struct OwnedFacilityState {
    std::string facilityId;
    long long readyDay{0};
    // Upgraded facilities (home gym, etc.) raise this above 1.
    int grade{1};
    // Pending expansion: old grade keeps operating until upgradeReadyDay.
    long long upgradeReadyDay{0};
    int pendingGrade{0};
};

struct OwnedPropertyState {
    std::string propertyId;
    std::vector<OwnedFacilityState> facilities;
    long long purchaseDay{0};
    bool rented{false};
    long long rentExpiryDay{0};
    int rentPaid{0};
    std::vector<PenAnimalState> animals;
    // Qi-array installation (0 = none) and its spirit-stone charge/upkeep.
    int arrayTier{0};
    double arrayChargeUnits{0.0};
    bool arrayEnabled{true};
    long long arrayLastUpkeepDay{-1};
    // Legacy single-crop land fields retained for old saves. Migrated into
    // the property's per-bed FarmState grid (state_.farms[propertyId]) or
    // consumed by the backward-compatible home crop commands.
    std::string farmCropId;
    long long farmPlantedDay{-1};
    long long farmReadyDay{0};
    long long pondNextYieldDay{0};
    int maids{0};
    int stewards{0};
    int restockBudget{0};
    long long lastRestockDay{-1};
    std::string lastRestockReceipt;
    // Facility business ledger (v55): additive bookkeeping only.
    int lastFacilityIncome{0};
    long long lastFacilityIncomeDay{-1};
    int facilityIncomeLifetime{0};

    bool hasFacility(const std::string& id) const {
        for (const auto& facility : facilities)
            if (facility.facilityId == id) return true;
        return false;
    }
    bool hasReadyFacility(const std::string& id, long long day) const {
        for (const auto& facility : facilities)
            if (facility.facilityId == id && day >= facility.readyDay) return true;
        return false;
    }
    int facilityGrade(const std::string& id) const {
        for (const auto& facility : facilities)
            if (facility.facilityId == id) return facility.grade;
        return 0;
    }
    int readyFacilityGrade(const std::string& id, long long day) const {
        for (const auto& facility : facilities)
            if (facility.facilityId == id && day >= facility.readyDay)
                return facility.grade;
        return 0;
    }
};

// One takeable line in a pending loot pile. Currency entries carry no itemId.
struct LootEntry {
    std::string entryId;
    std::string itemId;
    int quantity{0};
    std::string instanceId;
    int durability{0};
    Currency currency{Currency::Gold};
    bool isCurrency{false};
    // Taken from a locked or trespassed container: merchants may refuse it.
    bool stolen{false};
};

struct PendingLoot {
    bool active{false};
    std::string sourceName;
    std::string sourceKind;
    std::string townId;
    long long expiresDay{0};
    // The whole pile came from theft.
    bool stolen{false};
    std::vector<LootEntry> entries;
};

struct SiteRoomState {
    std::string kind; // enemy, chest, shrine, lore, empty, guardian
    std::string enemyProfileId;
    std::string lootTableId;
    std::string inscription;
    bool cleared{false};
    // Chest lock level (0 = unlocked); opened by force, blast, or stealth.
    int lockLevel{0};
};

// Wilderness transit (Phase U3): a journey in progress between nodes.
// Progress accrues only while walking (Travel/Wait kinds); camping,
// foraging, and sleeping pause it.
struct TransitState {
    bool active{false};
    std::string fromId;
    std::string toId;
    std::string fromKind; // town, location, waystation
    std::string toKind;
    std::string townId; // context town for encounters/weather
    std::string finalTownId; // town journeys: ultimate destination town
    std::string routeFromTownId; // town journeys: route origin for stop math
    int routeStartMinutes{0}; // cumulative minutes from route origin at leg start
    int cumulativeMinutes{0}; // destination cumulative minutes from route origin
    int totalMinutes{0};
    int traveledMinutes{0};
    double encounterCarryHours{0.0};
    std::string travelSkillId;
};

struct DiscoveredSiteState {
    std::string instanceId;
    std::string templateId;
    std::string parentId;
    std::string townId;
    bool ancient{false};
    long long clearedDay{-1};
    std::vector<SiteRoomState> rooms;
};

struct PlacedTrapState {
    std::string locationId;
    long long placedDay{0};
    int tier{0};
};

struct CheckpointState {
    bool has{false};
    Character character;
    // Crafting knowledge snapshot: ordinary death rolls recipes back to the
    // checkpoint (Phase K remembered-information catalog).
    CraftingState crafting;
};

// One persisted line of the world chronicle: what happened, where, and when.
// Importance 0 is ambient flavour, 1 is notable, 2 is major.
struct ChronicleEntry {
    long long day{0};
    int hour{0};
    std::string townId;
    std::string category;
    std::string text;
    int importance{0};
};

// A player-run market stall: stock, asking prices, and lifetime sales.
struct PlayerShopState {
    bool open{false};
    std::string townId;
    std::string buildingId;
    std::unordered_map<std::string, int> stock;
    std::unordered_map<std::string, int> prices;
    int goldEarned{0};
    // Staff-run supply chain (v55): optional owned property whose stored goods
    // a steward moves into the stall each day up to the target per item.
    std::string supplyPropertyId;
    bool autoSupplyEnabled{false};
    int autoSupplyTarget{5};
    long long lastAutoSupplyDay{-1};
    int autoSuppliedLast{0};
};

// A letter to or from an NPC. Outgoing letters carry the player's topic until
// they are delivered; the reply is generated from relationship and mood.
struct LetterState {
    std::string id;
    std::string npcId;
    std::string npcName;
    std::string topic;
    std::string reply;
    long long sentDay{0};
    long long deliverDay{0};
    bool delivered{false};
    bool read{false};
    // Optional small enclosure from a close correspondent.
    std::string attachmentItemId;
    int attachmentQuantity{0};
    bool attachmentClaimed{false};
};

// Physical-town layer: persisted door, container, alarm, and trespass state
// for one town. Keyed by town id in GameState::townSpace.
struct TownDoorState {
    bool open{false};
    bool broken{false};
    bool barred{false};
    bool alarmTriggered{false};
};

struct TownContainerState {
    bool looted{false};
    bool opened{false};
    int lockLevel{0};
};

struct TownSpaceState {
    // "buildingId:doorId" -> door state.
    std::unordered_map<std::string, TownDoorState> doors;
    // "buildingId:containerId" -> container state.
    std::unordered_map<std::string, TownContainerState> containers;
    // "buildingId:roomId" for rooms the player has seen.
    std::vector<std::string> discoveredRoomIds;
    int alarmLevel{0};
    long long alarmUntilDay{0};
    bool trespass{false};
    std::string trespassBuildingId;
    int playerGridX{1};
    int playerGridY{1};
    std::string currentBuildingId;
    std::string currentRoomId;
    // Detection escalation: unaware, suspicious, investigating, confronted,
    // hostile.
    std::string awareness{"unaware"};
    int suspicion{0};
    bool hidden{false};
};

// Player employment for contract work. Daily labor does not create a contract.
struct PlayerJobState {
    bool active{false};
    std::string jobId;
    std::string townId;
    std::string buildingId;
    std::string employerNpcId;
    std::string jobType{"contract"};
    int shiftStartHour{8};
    int shiftEndHour{16};
    int salaryPerShift{0};
    long long hiredDay{0};
    long long lastShiftDay{-1};
    int missedShifts{0};
    int standing{50};
};

// Compact persisted wilderness director record per visited area. Terrain and
// transient actors are never stored here; only aggregate pressures, cleared
// lairs and sparse harvested-node timestamps persist.
struct WildernessDirectorState {
    long long lastSimulatedDay{-1};
    double banditPressure{1.0};
    double beastPressure{1.0};
    double travellerTraffic{1.0};
    double resourcePressure{1.0};
    std::vector<std::string> clearedLairIds;
    // Stable terrain-derived resource node id -> world day last harvested.
    std::unordered_map<std::string, long long> harvestedResourceNodes;
};

// One batch of items left in a lit fire. The player chooses duration at
// placement; the batch resolves automatically when due (or early on demand).
struct FireBatchState {
    std::string id;
    std::string itemId;
    int quantity{1};
    double placedAtMinutes{0.0};
    double durationMinutes{0.0};
    bool resolved{false};
    std::string resultItemId;
    int resultQuantity{0};
};

// A persistent lit fire in the world: a player campfire keyed by wilderness
// area/cell, or a fixed town hearth keyed by town+building.
struct FireState {
    std::string id;
    std::string areaKey;
    std::string kind{"camp"}; // camp, hearth
    int x{0};
    int y{0};
    bool lit{true};
    std::vector<FireBatchState> batches;
};

struct GameState {
    bool hasCharacter{false};
    // Master Mode games keep their origination flag so sandbox controls remain
    // available in-game and across save/load.
    bool masterMode{false};
    bool hardcoreMode{false};
    bool verboseCombatLog{false};
    // When false (the default), encounters hand the player a choice between
    // fighting manually or letting the bout auto-resolve.
    bool autoResolveFights{false};
    // Combat intent hints (can be turned off for a purer read).
    bool showIntentHints{true};
    // Bounded world chronicle (newest last). Trimmed to the configured cap.
    std::vector<ChronicleEntry> chronicle;
    std::string worldTemplateId{"frontier"};
    // Whole-hour clock progress inside the current world day. Training and
    // other timed activities advance this accumulator and roll over into
    // advanceDay when it reaches 24 hours.
    double hoursIntoDay{0.0};
    ActivityState activity;
    PlayerJobState playerJob;
    // townId:buildingOrLocationId:jobId -> last day a daily shift was worked.
    std::unordered_map<std::string, long long> dailyJobLastWorked;
    std::string currentTownId{"green_river_town"};
    int townLastRestockDay{0};
    // townId -> "buildingId:itemId" -> remaining stock.
    std::unordered_map<std::string, std::unordered_map<std::string, int>> townStock;
    // Persisted dynamic shop assortment snapshots. Generated once per restock
    // epoch and kept stable across load/UI opens until the next restock.
    struct TownAssortmentState {
        long long restockEpoch{-1};
        long long generatedDay{-1};
        std::vector<std::string> itemIds;
    };
    std::unordered_map<std::string,
        std::unordered_map<std::string, TownAssortmentState>> townAssortments;
    // Living economy state (v53): market ledgers, caravans, buy orders,
    // auctions, and spirit-stone exchange pressure. See WorldSystems.h.
    std::unordered_map<std::string, TownMarketState> townMarkets;
    std::vector<CaravanState> caravans;
    std::unordered_map<std::string, std::vector<BuyOrderState>> buyOrders;
    std::vector<AuctionListingState> auctionListings;
    long long nextMarketId{1};
    // Quest boards and generated dynamic quest instances.
    std::unordered_map<std::string, QuestBoardState> questBoards;
    std::unordered_map<std::string, DynamicQuestState> dynamicQuests;
    long long nextQuestInstanceId{1};
    // Persisted NPC loadout snapshots and player discoveries.
    std::unordered_map<std::string, NpcLoadoutState> npcLoadoutStates;
    std::unordered_map<std::string, NpcObservationState> npcObservations;
    // Gathering ecology pressure keyed by "areaId|nodeId".
    std::unordered_map<std::string, double> gatherPressure;
    std::unordered_map<std::string, long long> gatherPressureDay;
    // Saved per-screen UI filter/sort preferences.
    std::unordered_map<std::string, UiScreenFilterState> uiFilters;
    // One-time promotion kit receipts (organization|character|rank). Persisted
    // so re-entering, saving, or loading never re-grants a rank reward.
    std::unordered_set<std::string> grantedPromotionKits;
    // townId -> exchange reserves.
    std::unordered_map<std::string, ExchangeState> townExchange;
    // townId -> daily town-pulse state (job board postings and active event).
    std::unordered_map<std::string, TownPulseState> townPulse;
    // organizationId -> task ids currently posted for members.
    std::unordered_map<std::string, std::vector<std::string>> organizationTaskPostings;
    long long organizationTasksPostedDay{0};
    // NPC id -> favor points earned through jobs, gifts, and lessons.
    std::unordered_map<std::string, int> npcFavor;
    // Exhaustion collapse strikes (Phase O): forced sleeps while starved and
    // deeply sleep-deprived; three strikes kill.
    int exhaustionStrikes{0};
    // Organization relations: orgA -> orgB -> score (-100 rival .. 100 allied).
    std::unordered_map<std::string, std::unordered_map<std::string, int>>
        organizationRelations;
    // Organization projects, town influence, roles, and internal politics.
    std::unordered_map<std::string, OrganizationWorldState> organizationWorld;
    // Service succession (Phase M3): "townId:buildingId" -> replacement keeper.
    std::unordered_map<std::string, std::string> serviceKeeperOverrides;
    // Outdoor location id when outside town proper; empty means town center.
    std::string currentLocationId;
    // Regional world map position. localArea* describe the cell whose local
    // wilderness is open; currentLocationId remains the authored location id
    // when the cell has one.
    int worldGridX{2};
    int worldGridY{15};
    std::string worldRegionTownId{"green_river_town"};
    bool inLocalArea{false};
    std::string localAreaTownId;
    int localAreaX{0};
    int localAreaY{0};
    std::string localAreaBiomeId;
    std::string localAreaLayer{"surface"};
    int localPlayerX{0};
    int localPlayerY{0};
    // Authored-wilds committed walk cell (transient controller writes each
    // cell it enters); valid only when wildsPlayerLocationId matches the
    // current location.
    int wildsPlayerX{-1};
    int wildsPlayerY{-1};
    std::string wildsPlayerLocationId;
    // Discover target key -> world day it was last attempted.
    std::unordered_map<std::string, long long> discoveryLastDay;
    // Gather node key ("location|item@day") -> hours harvested that day.
    std::unordered_map<std::string, int> nodeHarvests;
    // Location id -> beehive level (1..5) and last tend day.
    std::unordered_map<std::string, int> hiveLevels;
    std::unordered_map<std::string, long long> hiveLastTendDay;
    // Town farm building id or owned property id -> per-bed farm grid.
    std::unordered_map<std::string, FarmState> farms;
    long long lastTournamentDay{-1000000};
    CheckpointState checkpoint;
    // Up to six technique ids in quick-select order for combat screens.
    std::vector<std::string> techniqueDeck;
    // Techniques seen closely enough to study into learned form.
    std::vector<std::string> observedTechniques;
    // Technique id -> where/how it was seen. Observation is only possible for
    // techniques the character has actually encountered.
    std::unordered_map<std::string, std::string> encounteredTechniques;
    std::unordered_map<std::string, QuestState> quests;
    std::unordered_map<std::string, OwnedPropertyState> ownedProperties;
    std::unordered_map<std::string, std::vector<InventoryStack>> propertyStorage;
    PendingLoot pendingLoot;
    WitnessPursuitState witnessPursuit;
    // Correspondence with NPCs, delivered on the next day.
    std::vector<LetterState> letters;
    // Physical-town state per town (doors, containers, alarm, trespass).
    std::unordered_map<std::string, TownSpaceState> townSpace;
    // Background populace tombstones: townId -> bg id -> day killed (respawn
    // window filters them out of deterministic rosters; see PopulaceEngine).
    std::unordered_map<std::string, std::unordered_map<std::string, long long>>
        backgroundNpcDead;
    // Wild beast kill tombstones: placeId -> actor id -> day killed.
    std::unordered_map<std::string, std::unordered_map<std::string, long long>>
        wildBeastKills;
    // areaId -> compact wilderness director state. Runtime hidden-node reveal
    // sets are deliberately NOT persisted.
    std::unordered_map<std::string, WildernessDirectorState> wildernessDirectors;
    // Persistent lit fires (campfires, hearths) with active/ready batches.
    std::vector<FireState> fires;
    // Per-town economic reserve that pays wages and receives living costs.
    std::unordered_map<std::string, long long> townTreasury;
    // Soft-consequence jail: world day the sentence ends (0 = free).
    long long jailedUntilDay{0};
    std::string jailTownId;
    PlayerShopState shop;
    std::vector<DiscoveredSiteState> discoveredSites;
    std::string activeSiteId;
    int activeRoomIndex{0};
    // Splitmix64 state for the session RNG (persisted for reproducibility).
    std::uint64_t rngState{0x9E3779B97F4A7C15ull};
    TransitState transit;
    // Active intercity road segment when stopped at a waystation.
    std::string roadSegmentFromTown;
    std::string roadSegmentToTown;
    int roadSegmentTraveledMinutes{0};
    std::vector<std::string> visitedLocationIds;
    bool deathPending{false};
    std::string deathCause;
    std::string pendingHeirId;
    std::vector<PlacedTrapState> placedTraps;
    Character character;
    WorldSimulation world;
    CraftingState crafting;
};

} // namespace terra::core
