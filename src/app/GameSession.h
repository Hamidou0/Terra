#pragma once

#include "config/BalanceConfig.h"
#include "core/Combat.h"
#include "core/Command.h"
#include "core/DomainEvent.h"
#include "core/GameState.h"
#include "core/Rng.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/ActivityEngine.h"
#include "systems/AffinityProgressionEngine.h"
#include "systems/AttributeProgressionEngine.h"
#include "systems/CharacterGenerator.h"
#include "systems/CombatEngine.h"
#include "systems/CombatStyleEngine.h"
#include "systems/CraftingEngine.h"
#include "systems/CraftingKnowledgeEngine.h"
#include "systems/CraftingMinigames.h"
#include "systems/CultivationEngine.h"
#include "systems/DerivedStatsEngine.h"
#include "systems/EquipmentEngine.h"
#include "systems/FarmSystem.h"
#include "systems/BloodEngine.h"
#include "systems/TerrainHazardEngine.h"
#include "systems/ConsumableEngine.h"
#include "systems/InjuryEngine.h"
#include "systems/NeedsEngine.h"
#include "systems/PerceptionEngine.h"
#include "systems/UtilitySkillEngine.h"
#include "systems/NpcMindEngine.h"
#include "systems/TechniqueProgressionEngine.h"
#include "systems/TownEngine.h"
#include "systems/ItemCatalog.h"
#include "systems/NpcLoadoutGenerator.h"
#include "systems/WorldRegionEngine.h"
#include "systems/LocalAreaEngine.h"
#include "systems/QuestEngine.h"
#include "systems/TownPulseEngine.h"
#include "systems/TownMapEngine.h"
#include "systems/PopulaceEngine.h"
#include "systems/WildlifeEngine.h"
#include "systems/TownWalkController.h"
#include "systems/InfiltrationEngine.h"
#include "systems/EncounterEngine.h"
#include "systems/GatheringResolver.h"
#include "systems/WildernessEngine.h"
#include "systems/WildernessDirector.h"
#include "systems/WildernessMotion.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace terra::app {

enum class AppScreen {
    MainMenu,
    CharacterCreation,
    CharacterSheet,
    Inventory,
    Crafting,
    Cultivation,
    Sparring,
    World,
    DebugCombat,
    UiGallery
};

// Hazard exposure mode for time advance. Suppressed disables only standing-
// cell hazard exposure; blood ticks, injuries, needs, NPCs and time still run.
enum class HazardTickMode { Standing, Suppressed };

// Resolved training environment for an activity: town arena, home gym, or
// open wilderness. The fee and XP multiplier are captured when the run starts.
struct TrainingFacilityInfo {
    bool training{false};
    bool facility{false};
    int costPerHour{0};
    core::Currency currency{core::Currency::Gold};
    double xpMultiplier{1.0};
    std::string name;
};

struct SparringSetup {
    bool valid{false};
    // True when the bout is a real encounter handed over from the world
    // instead of arena practice.
    bool duel{false};
    std::string townId;
    std::string arenaBuildingId;
    std::string trainerId;
    std::string trainerName;
    std::string fightingGroup;
    std::string styleId;
    int trainerStyleLevel{0};
    core::CombatAITier aiTier{core::CombatAITier::Trained};
};

// A fight waiting on the player's choice between playing it out and letting
// it auto-resolve. Lives only in memory; the encounter is resolved before the
// game can be saved.
struct PendingBattle {
    bool active{false};
    core::Character opponent;
    std::string opponentName;
    // bandit, beast, deer, traveler, merchant, patrol, npc
    std::string kind;
    std::string profileId;
    std::string townId;
    std::string npcId;
    // Map-actor context for background populace / wild beast battles.
    std::string actorId;
    std::string placeId;
    // Bandit/wilderness-actor context (lair anchoring for lair assaults).
    std::string lairId;
    int severity{1};
    // Extra context for stateful encounters.
    std::string siteId;
    int roomIndex{0};
    bool darkPenalty{false};
    bool highTier{false};
    // Pack hunts chain one duel per animal.
    int packRemaining{0};
    std::string enemyProfileId;
    // Real group encounter (v4): all units including the primary opponent.
    // When non-empty, auto/manual resolution runs the shared EncounterEngine.
    std::vector<systems::EncounterUnitInput> groupEnemies;
    std::string groupArchetype;
    std::string enemyFormation{"none"};
    std::string terrain{"arena"};
    std::string weather{"clear"};
    double terrainModifier{1.0};
    std::vector<systems::BossPhaseDefinition> bossPhases;
    bool manualGroupLead{false};
};

class GameSession {
public:
    GameSession(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                const config::BalanceConfig& balance);

    core::GameState& state() { return state_; }
    const core::GameState& state() const { return state_; }
    core::Character& character() { return state_.character; }
    const core::Character& character() const { return state_.character; }
    bool hasCharacter() const { return state_.hasCharacter; }

    const registry::GameDataRegistry& data() const { return data_; }
    const registry::ItemRegistry& items() const { return items_; }
    // Realm-relative power classification (runtime cache, never serialized).
    const systems::PowerInfo* itemPowerInfo(const std::string& itemId) const;
    std::string itemPowerSummary(const std::string& itemId) const;
    // Crafted/instanced item resolution: runtime-only view plus classification.
    std::optional<core::ItemDefinition> itemDefinitionForStack(
        const std::string& itemId, const std::string& instanceId = {}) const;
    std::optional<systems::PowerInfo> powerInfoForStack(
        const std::string& itemId, const std::string& instanceId = {}) const;
    std::string itemPowerSummaryForStack(const std::string& itemId,
                                         const std::string& instanceId = {}) const;
    std::string techniquePowerSummary(const std::string& techniqueId) const;
    // Persisted observation ledger; UI renders only this, never live NPC gear.
    const core::NpcObservationState* npcObservation(const std::string& actorId) const;
    bool npcObservationStale(const std::string& actorId) const;
    int npcLoadoutRevision(const std::string& actorId) const;
    // Numeric normalized valuation (tier price power + spirit-stone currency)
    // computed from the resolved view; crafted instances use their final value.
    double itemNormalizedValue(const std::string& itemId,
                               const std::string& instanceId = {}) const;
    // Living economy actions (wrapped by MarketEngine for event logging).
    bool marketAuctionAvailable(const std::string& townId) const;
    bool fulfilBuyOrder(const std::string& townId, const std::string& orderId,
                        const std::string& itemId, int quantity, std::string& message);
    bool createAuctionListing(const std::string& townId, const std::string& itemId,
                              int quantity, int minimumBid, int durationDays,
                              std::string& message);
    bool placeAuctionBid(const std::string& listingId, int bid, std::string& message);
    bool dispatchCaravan(const std::string& originTownId,
                         const std::string& destinationTownId, std::string& message);
    // Multi-unit encounter layer (formations, terrain/weather, boss phases,
    // signature drops). The 1v1 combat math remains unchanged underneath.
    systems::EncounterOutcome resolveGroupEncounter(const systems::EncounterSetup& setup);
    const config::BalanceConfig& balance() const { return balance_; }
    systems::CultivationEngine& cultivation() { return cultivation_; }
    systems::CombatEngine& combat() { return combat_; }
    const systems::CombatEngine& combat() const { return combat_; }
    systems::DerivedStatsEngine& derived() { return derived_; }
    systems::AttributeProgressionEngine& progression() { return progression_; }
    systems::TechniqueProgressionEngine& techniques() { return techniqueProgression_; }
    const systems::TechniqueProgressionEngine& techniques() const { return techniqueProgression_; }
    systems::CombatStyleEngine& combatStyles() { return combatStyleEngine_; }
    const systems::CombatStyleEngine& combatStyles() const { return combatStyleEngine_; }
    systems::AffinityProgressionEngine& affinities() { return affinityProgression_; }
    systems::ActivityEngine& activities() { return activityEngine_; }
    systems::EquipmentEngine& equipment() { return equipmentEngine_; }
    systems::InjuryEngine& injuries() { return injuryEngine_; }
    systems::BloodEngine& bloodEngine() { return bloodEngine_; }
    systems::ConsumableEngine& consumables() { return consumableEngine_; }
    systems::NeedsEngine& needs() { return needsEngine_; }
    systems::PerceptionEngine& perception() { return perceptionEngine_; }
    systems::TownEngine& towns() { return townEngine_; }
    systems::QuestEngine& quests() { return questEngine_; }
    const systems::QuestEngine& quests() const { return questEngine_; }
    const registry::LocationDefinition* playerLocation() const { return currentLocation(); }
    systems::CraftingEngine& crafting() { return craftingEngine_; }
    const systems::CraftingEngine& crafting() const { return craftingEngine_; }
    systems::CraftingKnowledgeEngine& craftingKnowledge() { return craftingKnowledge_; }
    const systems::CraftingKnowledgeEngine& craftingKnowledge() const { return craftingKnowledge_; }
    // Executes a crafting request atomically and applies time, inventory, and
    // knowledge effects. Used by both the command path and the crafting UI.
    core::CraftResult craft(core::CraftRequest request);
    // Human-readable crafting station summary for a domain ("alchemy"/"forging").
    std::string craftStationInfo(const std::string& domain);
    int craftStationTier(const std::string& domain);
    // Current per-head bounty (gold, 0 = suspended) for display and claims.
    int bountyAmount(const std::string& townId, const std::string& kind) const;
    // Property customization: ready facilities improve the base property.
    double propertyBedQuality(const std::string& propertyId) const;
    int propertyStorageCapacity(const std::string& propertyId) const;
    // Training venue resolution for the UI and activity start: fee, currency,
    // XP multiplier, and display name. `buildingId` may be a town building or
    // an owned property id; `locationId` covers wilderness training.
    TrainingFacilityInfo trainingFacilityInfo(const std::string& activityId,
                                             const std::string& buildingId,
                                             const std::string& locationId = "") const;
    bool hasMount() const;
    double mountTravelFactor() const;
    // Hidden physical work speed: realm power curve divided by the body-time
    // factor. 1.0 for an average mortal; higher is faster. Used by farm work,
    // physical jobs, and manual commands.
    double physicalLaborSpeed() const;
    // Real-time town/wilds walking multiplier, clamped to the configured cap.
    double townWalkSpeedMultiplier() const;
    // Farm grids: create/resize on demand and read-only access for the UI.
    // A target is either a town farm building id or an owned property id with
    // a ready farm_plot facility. Owned-land farms use the same per-bed grid
    // and FarmSystem rules as town farm buildings.
    core::FarmState* farmForTarget(const std::string& targetId);
    core::FarmState* farmForBuilding(const std::string& buildingId);
    const core::FarmState* farm(const std::string& targetId) const;
    std::string farmTargetName(const std::string& targetId) const;
    bool canWorkFarm(const std::string& targetId, std::string* reason = nullptr) const;
    systems::FarmActionPreview previewFarmAction(const core::Command& command) const;
    // Employment: contract positions, slots, and daily-work limits.
    const core::PlayerJobState& playerJob() const { return state_.playerJob; }
    bool jobReservesPlayerSlot(const std::string& jobId,
                               const std::string& buildingId) const;
    int jobStaffCount(const std::string& jobId, const std::string& buildingId) const;
    bool dailyJobWorkedToday(const std::string& jobId,
                             const std::string& buildingId) const;
    double projectedFarmYield(const core::FarmCellState& cell,
                              const registry::FarmCropDefinition& crop) const;
    // Best learned movement technique's travel factor (mastery-scaled,
    // leg-availability gated); 1.0 when none is usable.
    double movementTravelFactor() const;
    // Divine Sense cost of deliberately sustaining the best movement art
    // for a trip of the given minutes (0 when no art applies).
    double movementTravelDivineSenseCost(double minutes) const;
    // Shared pure travel quote: execution and UI both consume this so
    // displayed durations can never diverge from actual travel time.
    struct TravelQuote {
        bool valid{false};
        std::string destinationId;
        bool toTown{false};
        int baseMinutes{0};
        double weatherMultiplier{1.0};
        double mountMultiplier{1.0};
        double movementMultiplier{1.0};       // after DS-affordability fallback
        double ropeMultiplier{1.0};
        int effectiveMinutes{0};
        double divineSenseCost{0.0};          // 0 when the art is blocked
        bool usesMovementArt{false};
        bool movementArtBlocked{false};       // mounted or insufficient Divine Sense
        bool usesTransit{false};
    };
    TravelQuote quoteTravelToTown(const std::string& townId) const;
    TravelQuote quoteTravelToLocation(const std::string& locationId) const;
    // Return travel from the current location back to the current town.
    // Rope factor applies when the current location is cliffside/peak.
    TravelQuote quoteLeaveLocation() const;
    // Legacy alias kept for existing callers/tests.
    TravelQuote quoteReturnToTown() const { return quoteLeaveLocation(); }
    // Real seconds per in-game minute while walking a transit leg (0 when
    // not in transit); used by the app's real-time clock pacing.
    double transitRealSecondsPerGameMinute() const;
    bool inTransit() const { return state_.transit.active; }
    // Regional world map and generated local wilderness.
    const systems::WorldRegion& worldRegion() const;
    const systems::WorldCell* worldCellAt(int x, int y) const;
    const systems::LocalArea& localArea() const;
    // Unified procedural wilderness view for the current authored wilds
    // location or generated regional local area. Empty/no-op in town.
    bool hasWildernessArea() const;
    const systems::WildernessArea& currentWildernessArea();
    const systems::WildernessArea& currentWildernessArea() const;
    // Runtime-only hidden-resource discovery. Cleared on leaving an area and
    // never serialized. Divine Sense is the only active reveal channel.
    bool isResourceRevealed(const std::string& nodeId) const;
    bool divineSenseScan(std::string& message);
    void clearWildernessReveal();
    std::vector<systems::WildernessActor> currentWildernessActors() const;
    // Advances the transient deterministic wilderness roamer layer. Motion is
    // runtime-only, never serialized, and uses the current area's walkable grid.
    void advanceWildernessMotion(double seconds);
    bool wildernessActorVisualPosition(const std::string& actorId,
                                       double& gridX, double& gridY) const;
    bool beginWildernessBanditEncounter(const std::string& actorId,
                                        std::string& message);
    // Unified world-object interactions (replace authored wilderness menu
    // buttons): resource harvest, actor engagement, and lair assault.
    bool gatherWorldResource(const std::string& nodeId, std::string& message);
    // Shoreline fishing: available whenever the player stands orthogonally
    // beside a water tile. Reuses the existing gather/fishing yield rules and
    // records depletion under a stable water-cell node ID.
    bool hasAdjacentWater(int* waterX = nullptr, int* waterY = nullptr) const;
    bool canFishAtWater() const { return hasAdjacentWater(); }
    bool fishAtWater(std::string& message);
    // Lit fires: campfire creation, proximity lookup, timed batches, early
    // removal, collection, and world-clock resolution. Fire state persists.
    void advanceFires();
    bool makeCamp(std::string& message);
    std::string nearbyFireId() const;
    std::string nearbyFireName() const;
    const core::FireState* fireState(const std::string& fireId) const;
    bool addItemToFire(const std::string& fireId, const std::string& itemId,
                       int quantity, int durationMinutes, std::string& message);
    bool resolveFireBatchEarly(const std::string& fireId, const std::string& batchId,
                               std::string& message);
    bool collectFireBatch(const std::string& fireId, const std::string& batchId,
                          std::string& message);
    bool engageWorldActor(const std::string& actorId, std::string& message);
    bool assaultWildernessLair(const std::string& lairId, std::string& message);
    std::string clearWildernessLair(const std::string& lairId);
    const systems::WorldCell* currentWorldCell() const;
    // Authoritative per-(town,hour) NPC stand cells shared by map drawing and
    // attack range checks, so the marker a player clicks is the cell tested.
    std::vector<systems::NpcSlot> townNpcSlots(
        const registry::TownDefinition& town, int hour) const;
    // Resolves an attackable actor's current grid cell in the active map
    // (town named/background NPC or local/wilds beast), matching its marker.
    bool actorAttackCell(const std::string& actorId, systems::GridPoint& cell) const;
    bool isActorWithinAttackRange(const std::string& actorId) const;
    // Transient walk-to-attack approach state. Pressing attack out of range
    // walks to the nearest reachable adjacent cell and attacks on arrival.
    bool hasPendingAttackApproach() const;
    std::uint64_t pendingAttackApproachSerial() const;
    bool pendingWildernessAttackPath(std::vector<systems::GridPoint>& path,
                                     std::uint64_t& serial) const;
    std::string completePendingWildernessAttackApproach();
    void cancelPendingAttackApproach();
    // Real simulated townsfolk currently standing in the open local area or a
    // named location. Used to place visitor markers on local maps.
    std::vector<const core::Npc*> localAreaVisitors() const;
    std::vector<const core::Npc*> locationVisitors(const std::string& locationId) const;
    bool inLocalWilds() const {
        return state_.inLocalArea || !state_.currentLocationId.empty();
    }
    std::string currentBiomeId() const;
    std::string currentBiomeName() const;
    // Local cosmological state used by cultivation methods and combat skills.
    struct EnvironmentConditions {
        double sunlight{0.0};
        double yang{0.5};
        double yin{0.5};
        std::string timeOfDay{"day"};
        std::string layer{"surface"};
        bool outdoor{true};
        bool moonlight{false};
    };
    EnvironmentConditions environmentConditions() const;
    std::string environmentSummary() const;
    double environmentAttunement(const std::string& attunementId) const;
    // Multiplier applied to a combat technique's damage/defence from terrain,
    // layer, time, sunlight, Yang, and Yin. 1.0 when the skill has no profile.
    double skillEnvironmentFactor(
        const registry::TechniqueDefinition& technique) const;
    double skillEnvironmentFactor(const std::string& techniqueId) const;
    // Updates the player's cell inside the current local wilderness.
    void setLocalPlayerCell(int x, int y);
    // Clamps saved authored-wilds/local-cell positions after load or resize.
    void clampWildernessPlayerPosition();
    bool currentPlayerMapCell(systems::GridPoint& cell) const;
    bool startAttackApproach(const std::string& actorId, std::string& message);
    std::string attackActorName(const std::string& actorId) const;
    // Commits one cell of the generated-wilderness walk controller (the
    // authored-wilds model): moves the player to a walkable cell and rolls
    // the per-cell travel encounter. Returns the encounter message, "" when
    // nothing happened. No per-step time/attunement cost.
    std::string commitLocalWalkCell(int x, int y);
    // Snaps the player's town-space cell to the nearest walkable cell when a
    // layout change stranded it (indoor positions are left alone).
    void clampTownPlayerPosition(const registry::TownDefinition& town);
    // Steps out of the current building (alarm consequences included);
    // returns the leave message, or "" when not indoors.
    std::string leaveBuildingInternal();
    // Travel skill selection (persisted): running/flying/movement arts.
    bool setSelectedTravelSkill(const std::string& skillId, std::string& message);
    void ensureTravelSkills();
    // Records the committed cell of the authored-wilds walk controller.
    void setWildsPlayerCell(int x, int y);
    // Re-centres the regional world map on a town after long-distance travel.
    void enterTownRegion(const std::string& townId);
    bool hasLight() const;
    // NPC interaction (Phase N): dialogue topics, gifting, and queries.
    std::string talkToNpc(const std::string& npcId, const std::string& topic,
                          const std::string& subjectId = "") const;
    bool giftToNpc(const std::string& npcId, const std::string& itemId, std::string& message);
    int hirePrice(const std::string& npcId) const;
    // Living Towns: persisted world chronicle and the town-life digest.
    void recordChronicle(const std::string& category, const std::string& text,
                         int importance = 1, const std::string& townId = "");
    std::vector<std::string> townDigest(const std::string& townId, int limit = 6) const;
    // Physical-town layer: map position, doors, interiors, and infiltration.
    const core::TownSpaceState& townSpace() const;
    // Real-time walking across the town grid. The controller is transient and
    // never serialized; the committed cell is written into TownSpaceState.
    const systems::TownWalkState& townWalk() const { return townWalk_.state(); }
    void updateTownWalk(double elapsedSeconds);
    void cancelTownWalk();
    // One-shot arrival/auto-entry message for the status line.
    std::string consumeTownWalkNotice();
    const registry::TownBuildingDefinition* currentBuilding() const;
    const registry::TownInteriorDefinition* currentInterior() const;
    const registry::InteriorRoomDefinition* currentRoom() const;
    bool townHasItem(const std::string& itemId) const;
    // Human-readable where/about/feeling lines for the people panel.
    std::string npcPresence(const core::Npc& npc) const;
    std::string npcMood(const core::Npc& npc) const;
    std::string npcMoodReason(const core::Npc& npc) const;
    // Favor tier: 0 stranger, 1 acquaintance, 2 friendly, 3 trusted, 4 kin.
    int favorTier(const std::string& npcId) const;
    std::string favorTierName(int tier) const;
    // [startHour, endHour) blocks for the NPC's day; end may be 24.
    std::vector<std::pair<int, int>> npcScheduleBlocks(const core::Npc& npc) const;
    std::vector<std::string> availableTalkTopics(const std::string& npcId) const;
    // Records that a technique was seen in combat or taught, so it can be
    // studied in the Technique Workshop's observation tab.
    void noteEncounteredTechnique(const std::string& techniqueId, const std::string& source);
    // Appends a day-stamped memory to an NPC (bounded), shown in their panel.
    void rememberNpcEvent(const std::string& npcId, const std::string& text);
    // Insight read of an NPC's mood, and a once-per-day Charm attempt.
    bool readNpcMood(const std::string& npcId, std::string& message);
    bool charmNpc(const std::string& npcId, std::string& message);
    // Spends an hour courting an NPC (once per day, raises courtship and favor).
    bool courtNpc(const std::string& npcId, std::string& message);
    // Witnesses around the player and the pursuit that follows a killing.
    int witnessCount() const;
    bool pursueWitnesses(std::string& message);
    bool abandonWitnesses(std::string& message);
    bool payBounty(std::string& message);
    // Correspondence: send a topic letter to any living NPC; replies arrive
    // the next day.
    bool sendLetter(const std::string& npcId, const std::string& topic,
                    std::string& message);
    bool claimLetterEnclosure(const std::string& letterId, std::string& message);
    // Rolls a daily errand for named NPCs and resolves accept/decline.
    void rollNpcRequests();
    bool acceptNpcRequest(const std::string& npcId, std::string& message);
    bool declineNpcRequest(const std::string& npcId, std::string& message);
    bool fulfillNpcRequest(const std::string& npcId, std::string& message);
    // NPC mind evaluation (Phase M): detailed hourly decisions + actions.
    void applyNpcMinds();
    void summarizeDistantNpcs();
    const core::Npc* findNpc(const std::string& npcId) const;
    // Background populace: deterministic roster for a town minus tombstoned
    // members inside their respawn window.
    std::vector<systems::BackgroundNpc> backgroundNpcs(
        const std::string& townId) const;
    std::optional<systems::BackgroundNpc> findBackgroundNpc(
        const std::string& bgId) const;
    // Wild beasts for a place (authored location id or generated area id),
    // minus tombstoned members inside their respawn window.
    std::vector<systems::WildBeast> wildBeastsAt(const std::string& placeId) const;
    std::optional<systems::WildBeast> findWildBeast(const std::string& actorId) const;
    bool hasCompass() const;
    bool hasSpyglass() const;
    int butcheryTier() const;
    static constexpr int MapGridCols = 25;
    static constexpr int MapGridRows = 19;
    struct TravelMapNode {
        std::string id;
        std::string label;
        std::string kind; // town, location, waystation, site
        std::string townId;
        double x{0.0};
        double y{0.0};
        int gridX{0};
        int gridY{0};
        bool current{false};
        bool discovered{true};
        // Map visibility (Phase U2): towns and waystations always; regular
        // locations only while in their town.
        bool visible{true};
        int tint{0}; // towns: 0 neutral, 1 suppressed, 2 bandits, 3 beasts
    };
    std::vector<TravelMapNode> travelMapNodes() const;
    double guardStaffingFactor(const std::string& townId) const;
    struct RawFoodProfile {
        bool organic{false};
        double hungerReduction{0.0};
        double qiRecoveryPercent{0.0};
        double fatigueRecovery{0.0};
        double toxicity{0.0};
        std::string risk;
    };
    // Derived, read-only food profile for organic crafting materials. Used by
    // Eat and item inspection so raw ingredients share one interpretation.
    RawFoodProfile rawFoodProfile(const std::string& itemId) const;
    bool isOrganicMaterial(const std::string& itemId) const;
    // Transient property presence: set only by EnterProperty for an owned
    // property in the current town; cleared by travel/leave. It is not saved.
    const std::string& presentPropertyId() const { return presentPropertyId_; }
    bool atProperty(const std::string& propertyId) const;
    int cookingLevel() const {
        return std::min(10, static_cast<int>(character().cookingExperience / 60.0));
    }
    // Deterministic RNG access (tests/debug): seed or draw the next value.
    void seedRng(std::uint64_t seed) {
        rng_.state = seed;
        state_.rngState = seed;
    }
    double nextRandom01() { return rng_.nextDouble(); }
    core::CraftResult previewCraft(const core::CraftRequest& request) const;
    const core::CraftedItemInstance* craftedItem(const std::string& instanceId) const;
    // Material knowledge and discovery.
    bool isMaterialKnown(const std::string& materialId) const;
    std::string materialDisplayName(const std::string& materialId) const;
    // Marks currently held crafting materials as encountered.
    void recordEncounteredMaterials();
    // Starts a timed study of a broad knowledge list, an individual sample, or
    // both (a list through a formal teacher).
    bool beginKnowledgeStudy(const std::string& listId, const std::string& materialId,
                             const std::string& teacherId, std::string& message);
    int realmTier() const;
    // Consumes crafting materials after a failed minigame. Returns false and
    // leaves inventory untouched when the requested lots are not available.
    bool consumeCraftingMaterials(const std::vector<core::MaterialLot>& lots,
                                  std::string& message);
    const core::Npc* npc(const std::string& persistentId) const;
    // Crafting domain that can appraise a crafted item, inferred from its
    // matched schematic or output family.
    std::string craftingDomainForItem(const core::CraftedItemInstance& item) const;
    // Service fee for appraising a crafted item at a crafting NPC.
    int appraisalFee(const core::CraftedItemInstance& item) const;
    // Crafting domain that appraises a raw material, by registry category.
    std::string craftingDomainForMaterial(const std::string& category) const;
    // Service fee for full material appraisal (0 if not a known material).
    int appraisalFeeForMaterial(const std::string& materialId) const;
    // True when the material is known and every trait has been observed.
    bool isMaterialFullyIdentified(const std::string& materialId) const;
    // Technique stats with mastery, affinity, equipped-weapon, and combat-style effects.
    core::CombatSkill combatSkill(const core::Character& character,
                                  const registry::TechniqueDefinition& technique) const;
    // Basic attacks generated by equipped weapons (main/off hand), in addition
    // to learned techniques and innate attached skills.
    std::vector<registry::TechniqueDefinition> weaponBasicTechniques(
        const core::Character& character) const;
    // Arena handoff: validates the trainer and style, then exposes the setup to
    // the sparring screen. Sparring is only enterable through this path.
    bool beginSparring(const std::string& trainerId, const std::string& styleId,
                       std::string& message);
    const SparringSetup& sparringSetup() const { return sparringSetup_; }
    void clearSparringSetup() {
        sparringSetup_ = SparringSetup{};
        sparringBoutActive_ = false;
    }
    // True from the moment a bout's rounds begin until the bout resolves. All
    // screen navigation and wilderness exits are locked while active.
    bool sparringBoutActive() const { return sparringBoutActive_; }
    void setSparringBoutActive(bool active) { sparringBoutActive_ = active; }
    // Organization progression: apply, task completion, and social summaries.
    bool applyToOrganization(const std::string& organizationId, std::string& message);
    bool startOrganizationTask(const std::string& organizationId,
                               const std::string& taskId, std::string& message);
    bool buyOrganizationStock(const std::string& organizationId,
                              const std::string& itemId, std::string& message);
    // Explicit rank milestones merged with any deterministic stock kit.
    std::vector<std::string> organizationStockItemIds(
        const std::string& organizationId, const std::string& rankId) const;
    // Explicit NPC progression hook: regenerates budget-derived gear under a
    // new tier/rank while preserving pinned/signature items. Also called by
    // the daily rank/realm progression pass.
    bool upgradeNpcLoadout(const std::string& actorId, const std::string& reason);
    std::string npcSocialSummary(const core::Npc& npc) const;
    // Tavern life: share a meal with a present NPC and read the daily board.
    bool shareMealWithNpc(const std::string& npcId, std::string& message);
    bool familyDinner(std::string& message);
    bool lendCoinToNpc(const std::string& npcId, int amount, std::string& message);
    bool playTavernGame(const std::string& npcId, const std::string& game,
                        int wager, std::string& message);
    bool playFestivalStall(const std::string& kind, std::string& message);
    bool listenTavernRumors(bool buyRound, std::string& message);
    // Combat choice: an encounter pauses until the player picks manual or auto.
    const PendingBattle& pendingBattle() const { return pendingBattle_; }
    bool hasPendingBattle() const { return pendingBattle_.active; }
    core::Character* pendingBattleOpponent() { return &pendingBattle_.opponent; }
    void queuePendingBattle(core::Character opponent, const std::string& kind,
                            const std::string& profileId, const std::string& npcId = "");
    // Attach multi-unit encounter data to the pending battle. The first entry
    // must correspond to the primary opponent (used as the lead in manual play).
    void configurePendingGroup(std::vector<systems::EncounterUnitInput> enemies,
                               const std::string& enemyFormation,
                               const std::string& archetype,
                               const std::string& terrain,
                               const std::string& weather);
    bool pendingBattleIsGroup() const { return !pendingBattle_.groupEnemies.empty(); }
    void beginPendingBattleDuel();
    void autoResolvePendingBattle();
    void resolvePendingBattle(bool won, int rounds = 0);
    // Training cap for a trainer/style pair. Returns 0 when the trainer does
    // not teach the style.
    int trainerStyleLevel(const std::string& trainerId, const std::string& styleId) const;
    const registry::CombatStyleTrainingOffer* trainerOffer(const std::string& trainerId,
                                                           const std::string& styleId) const;
    bool isActivityOfferedAt(const std::string& activityId, const std::string& buildingId,
                             const std::string& actorId,
                             const std::string& locationId = "") const;
    struct ClinicInfo {
        std::string buildingId;
        std::string name;
        std::string doctorName;
        int doctorTier{1};
        double minNodeIntegrity{0.8};
        int fee{50};
        bool open{false};
        std::string reason;
    };
    // Clinics in the current town, with the on-duty doctor at each. Rows are
    // ordered by doctor tier (best first) and never imply remote treatment.
    std::vector<ClinicInfo> currentTownClinics() const;
    bool isInsideClinic(const std::string& buildingId) const;
    // Returns a disabled/eligible reason for treating one injury at a clinic.
    bool injuryTreatableAtClinic(const core::Injury& injury, const ClinicInfo& clinic,
                                 std::string& reason) const;
    systems::CharacterGenerator generator() const { return systems::CharacterGenerator(data_, items_, balance_); }

    void beginNewGame(core::Character character, const std::string& worldTemplateId = "frontier",
                      bool masterMode = false, bool hardcoreMode = false);
    using HazardTickMode = terra::app::HazardTickMode;
    // Clear the live run before character creation so a new game cannot inherit
    // the previous run's world, NPCs, clock, activity, or events.
    void resetForNewGame();
    // Monotonic run identifier so UI caches can reset across new games/loads.
    int sessionGeneration() const { return sessionGeneration_; }
    core::CommandResult execute(const core::Command& command);
    // Advances the in-game clock by whole hours, rolling complete days through
    // the normal day-advance path.
    void advanceHours(double hours, bool allowSleepDeprivationNap = true,
                      HazardTickMode hazardMode = HazardTickMode::Standing,
                      bool pendingBurnLethal = false);
    // Clock cost of a manual/physical act after physicalLaborSpeed. The floor
    // keeps high-realm crafting/repairs from becoming zero-time.
    double physicalDurationHours(double baseHours,
                                 double minimumHours = 1.0 / 60.0) const;
    // Re-applies the Strength-based carry-weight bonus after attributes or
    // equipment change.
    void refreshCarryCapacity();
    // Queues an interruption for the active timed activity. The next activity
    // hour stops before applying, so completed hours are never replayed.
    void interruptActivity(const std::string& reason);
    void recordEvent(core::DomainEventType type, const std::string& message);

    const std::vector<core::DomainEvent>& events() const { return events_; }
    // World events recorded since the player last opened the Events tab.
    int unreadWorldEvents() const { return unreadWorldEvents_; }
    void markWorldEventsRead() { unreadWorldEvents_ = 0; }
    void setStatus(std::string message) { status_ = std::move(message); }
    const std::string& status() const { return status_; }
    bool save(std::string& message);
    bool load(std::string& message);
    bool saveExists() const;
    const std::string& savePath() const { return savePath_; }
    void setSavePath(const std::string& path) { savePath_ = path; }
    int saveSlot() const { return saveSlot_; }
    void setSaveSlot(int slot);
    // Ordinary death restores the settlement checkpoint; hardcore death and
    // old-age death are permanent (legacy artifact written, save deleted).
    bool handleLethalDeath(const std::string& cause);
    bool runAutoBout(core::Character& opponentCharacter, int& rounds);
    std::string resolveTravelEncounter(const std::string& townId, double chanceScale);
    bool restoreCheckpoint();
    bool hasEligibleHeir() const;
    std::string pendingHeirName() const;
    bool continueAsHeir();
    double worldClockSpeedMultiplier() const { return worldClockSpeedMultiplier_; }
    void setWorldClockSpeedMultiplier(double value) {
        worldClockSpeedMultiplier_ = std::clamp(value, 0.1, 4.0);
    }
    // Local environment reads used by cultivation, the HUD, and local maps.
    double currentAmbientDensity() const;
    double currentElementalFactor() const;
    double methodEnvironmentFactor() const;
    // Active method definition/resistance query used by hazard telemetry/UI.
    const registry::MethodDefinition* activeMethodDefinition() const;
    double activeHazardResistance(const std::string& hazardId) const;
    struct HazardEstimate {
        std::string id;
        std::string name;
        double burnPerTick{0.0};   // estimated total integrity damage per 10m tick
        double toxinPerTick{0.0};  // estimated total toxin load per 10m tick
        double resistance{0.0};    // active method mitigation applied
        double affinity{1.0};      // active method cultivation hazard affinity
        double qiScale{1.0};
    };
    std::vector<HazardEstimate> estimateHazards(
        const std::vector<systems::HazardInstance>& hazards,
        double cellQi) const;

private:
    void advanceDay();
    void advanceNpcEmployment();
    void finishContractShift(bool completed);
    const registry::ActivityDefinition* activityDefinition(const std::string& id) const;
    int contractSalaryFor(const registry::ActivityDefinition& activity) const;
    std::string jobPlaceId(const core::Command& command) const;
    const registry::TownBuildingDefinition* farmBuilding(
        const std::string& buildingId) const;
    const registry::TownDefinition* farmTown(const std::string& buildingId) const;
    const registry::TownDefinition* farmTargetTown(const std::string& targetId) const;
    core::FarmState& ensureFarm(const std::string& targetId);
    void ensureExistingFarmShape(const std::string& targetId, core::FarmState& farm);
    void transferLegacyPropertyFarm(const std::string& propertyId,
                                    core::OwnedPropertyState& owned,
                                    core::FarmState& farm);
    void deliverLetters();
    // Daily agent-to-agent knowledge pass for the autonomous society.
    void spreadInformation();
    // Low-value stolen goods shed their mark after a few days; high-value
    // items keep it.
    void decayStolenGoods();
    // Daily customer traffic at the player's market stall.
    void runPlayerShop();
    double ambientForTown(const std::string& townId) const;
    void awardEnvironmentAttunement(double hours);
    bool discoverTargetInfo(const std::string& kind, const std::string& targetId,
                            std::string& name, double& difficulty,
                            std::vector<std::string>& facts, double& targetScore) const;
    // Builds all candidate perception facts for a named/background NPC plus
    // the target's outclassing profile. Areas/channels are filtered later by
    // PerceptionEngine::discoverObserved.
    bool buildNpcObservation(const std::string& actorId, std::string& name,
                             double& difficulty, double& targetScore,
                             std::vector<systems::ObservationFact>& facts,
                             systems::PerceptionProfile& profile,
                             int& revision);
    void ensureNpcLoadoutSnapshot(core::Npc& npc);
    void grantPromotionKits(const std::string& organizationId,
                            const std::string& previousRankId,
                            const std::string& newRankId);
    void refreshNpcProgression();
    systems::GatherEnvironment gatherEnvironmentFor(const std::string& townId) const;
    void appendEquippedLoot(const core::Character& character);
    const registry::LocationDefinition* currentLocation() const;
    std::vector<systems::HazardInstance> playerCellHazards() const;
    double playerCellHazardQi() const;
    void recordHazardExposure(const systems::HazardExposureResult& result,
                              const std::vector<systems::HazardInstance>& hazards);
    void advanceHoursStep(double hours, bool allowSleepDeprivationNap,
                          HazardTickMode hazardMode = HazardTickMode::Standing,
                          bool pendingBurnLethal = false);
    // Traversal aggregate advance: resolves lethal outcomes only after the
    // full traversed prefix has advanced the world clock, needs, cultivation
    // and NPCs, so death never truncates the elapsed prefix.
    void advanceHoursTraversalAggregate(double hours, bool pendingBurnLethal);
    bool sleepDeprived() const;
    bool maybeBeginSleepDeprivationNap(double hours);
    void ensureTownContent();
    // Distributes NPCs across each town's residence buildings by household.
    void assignNpcHomes();
    void ensureInventoryInstances();
    core::Character makeProfileEnemy(const registry::EnemyProfileDefinition& profile,
                                     int tier, unsigned seed);
    void awardLootPile(const std::string& tableId, const std::string& sourceName,
                       const std::string& sourceKind,
                       const std::string& containerProfileId = {},
                       int lockLevel = 0, int qualityBonus = 0);
    // Adds a gathering/farming yield to the pending loot pile instead of the
    // pack, so huge realm-scaled hauls can be inspected and taken selectively.
    void addGatheredLoot(const std::string& itemId, int quantity,
                         const std::string& sourceName);
    // Shared post-fight consequences for attacking a townsperson.
    std::string applyNpcAttackOutcome(const std::string& npcId, bool won);
    std::string applyBackgroundNpcAttackOutcome(const std::string& bgId, bool won);
    std::string applyWildBeastAttackOutcome(const std::string& actorId,
                                            const std::string& placeId, bool won);
    core::Character materializeBackgroundOpponent(
        const systems::BackgroundNpc& npc);
    std::vector<systems::WildBeast> generateWildBeasts(
        const std::string& placeId) const;
    // Wilderness transit (Phase U3): arrival resolution shared by instant
    // short legs and in-progress journeys.
    void arriveFromTransit();
    void startTransit(const std::string& fromId, const std::string& fromKind,
                      const std::string& toId, const std::string& toKind,
                      const std::string& townId, const std::string& finalTownId,
                      int totalMinutes);
    // Full-inventory pile for killed named NPCs; standard seeded table plus
    // a rare surprise for background NPCs.
    void awardNpcInventoryPile(const core::Npc& npc);
    void awardBackgroundLootPile(const core::Npc& npc);
    bool takeLootEntry(const std::string& entryId, int quantity, std::string& message);
    void discardLootOnTravel();
    struct CraftStation {
        bool available{false};
        int tier{-1};
        std::string source;
    };
    CraftStation resolveCraftStation(const std::string& domain) const;
    void applyStationQuality(core::CraftResult& result, const CraftStation& station) const;
    int townTierIndex(const std::string& townId) const;
    std::string weatherKindFor(const std::string& townId) const;
    double weatherTravelMultiplier(const std::string& townId) const;
    TravelQuote finishTravelQuote(TravelQuote quote) const;
    bool banditSuppressed(const std::string& townId) const;
    // Physical-town helpers: escalate detection while intruding and raise the
    // town alarm after loud or alarmed actions.
    void updateTownDetection(const std::string& buildingId, bool noisy);
    void raiseTownAlarm(const std::string& buildingId, const std::string& reason);
    void clearTownIntrusion(const std::string& townId);
    double townWalkSecondsPerCell() const;
    int penUsedUnits(const core::OwnedPropertyState& owned) const;
    const core::Npc* findHeirNpc() const;
    void applyBanditSuppression(const std::string& townId);

    void generateSiteRooms(core::DiscoveredSiteState& site,
                           const registry::HiddenSiteTemplateDefinition& tmpl,
                           unsigned seed);
    bool revealSite(const registry::HiddenSiteTemplateDefinition& tmpl,
                    const std::string& parentId, const std::string& townId,
                    std::string& message);
    const registry::HiddenSiteTemplateDefinition* pickSiteTemplate(
        const std::string& parentKind, int tierIndex, bool ruinsOnly,
        unsigned seed) const;
    std::string maybeRevealSiteByLuck(const std::string& locationId);
    void updateNpcLocations();
    void finishKnowledgeStudy(const std::string& targetId);
    // Clears transient caches/battle/interruption state that lives outside
    // GameState and advances the UI session generation.
    void resetTransientRunState();

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
    systems::ItemCatalog catalog_;
    systems::NpcLoadoutGenerator loadoutGenerator_;
    core::GameState state_;
    // Deterministic region/local-area caches. They are rebuilt when the town,
    // cell, layer, or day changes and are never serialized.
    mutable systems::WorldRegion worldRegionCache_;
    mutable std::string worldRegionCacheKey_;
    mutable systems::LocalArea localAreaCache_;
    mutable std::string localAreaCacheKey_;
    mutable systems::WildernessArea wildernessAreaCache_;
    mutable std::string wildernessAreaCacheKey_;
    mutable std::string wildernessRevealAreaId_;
    mutable std::unordered_set<std::string> revealedResourceIds_;
    // Runtime-only defeated actor ids within this visit/session; never saved.
    std::unordered_set<std::string> defeatedWildernessActors_;
    core::SeededRng rng_;
    systems::CultivationEngine cultivation_;
    systems::CombatEngine combat_;
    systems::DerivedStatsEngine derived_;
    systems::AttributeProgressionEngine progression_;
    systems::TechniqueProgressionEngine techniqueProgression_;
    systems::CombatStyleEngine combatStyleEngine_;
    systems::AffinityProgressionEngine affinityProgression_;
    systems::ActivityEngine activityEngine_;
    systems::FarmSystem farmSystem_;
    systems::EquipmentEngine equipmentEngine_;
    systems::InjuryEngine injuryEngine_;
    systems::BloodEngine bloodEngine_;
    systems::ConsumableEngine consumableEngine_;
    systems::NeedsEngine needsEngine_;
    systems::PerceptionEngine perceptionEngine_;
    systems::TownEngine townEngine_;
    systems::TownPulseEngine townPulseEngine_;
    systems::TownWalkController townWalk_;
    std::string townWalkNotice_;
    struct AttackApproachState {
        bool active{false};
        std::string actorId;
        std::string contextKey; // "town:<townId>" or "wild:<areaId>"
        std::vector<systems::GridPoint> path;
        std::uint64_t serial{0};
    };
    AttackApproachState attackApproach_;
    mutable std::string townSlotCacheKey_;
    mutable std::vector<systems::NpcSlot> townSlotCache_;
    systems::InfiltrationEngine infiltrationEngine_;
    systems::UtilitySkillEngine utilityEngine_;
    systems::NpcMindEngine mindEngine_;
    systems::QuestEngine questEngine_;
    systems::CraftingEngine craftingEngine_;
    systems::CraftingKnowledgeEngine craftingKnowledge_;
    std::vector<core::DomainEvent> events_;
    int unreadWorldEvents_{0};
    SparringSetup sparringSetup_;
    bool sparringBoutActive_{false};
    mutable systems::WildernessMotion wildernessMotion_;
    bool activityInterruptRequested_{false};
    // While true, ordinary hourly advancement holds hunger and sleep need at
    // 30 (70% on the wellbeing bars) for clinic time-skipping.
    bool clinicTimeSkip_{false};
    // Transient: player is physically at this owned property. Cleared on
    // leaving, travel, town change and never serialized.
    std::string presentPropertyId_;
    bool traveling_{false};
    // One-shot state bridges hazard/animation call sites into the aggregate
    // time advance without changing saved state.
    bool lethalAdvanceStop_{false};
    bool deferLethalResolution_{false};
    bool deferredLethalPending_{false};
    std::string deferredLethalCause_;
    bool hazardActivityInterrupted_{false};
    int hazardInterruptedCompleted_{0};
    int hazardInterruptedTotal_{0};
    int lastMindHour_{-1};
    bool updateNpcExhaustion(core::Npc& npc);
    std::string activityInterruptReason_;
    int lastStarvationEventDay_{-1};
    int lastNpcLocationHour_{-1};
    int lootSaltCounter_{0};
    PendingBattle pendingBattle_;
    int duelSerial_{0};
    double sleepDeprivationCheckHours_{0.0};
    double worldClockSpeedMultiplier_{0.5};
    std::string savePath_;
    int saveSlot_{1};
    std::string status_;
    int sessionGeneration_{0};
};

} // namespace terra::app
