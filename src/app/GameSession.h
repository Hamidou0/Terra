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
#include "systems/InjuryEngine.h"
#include "systems/NeedsEngine.h"
#include "systems/PerceptionEngine.h"
#include "systems/UtilitySkillEngine.h"
#include "systems/NpcMindEngine.h"
#include "systems/TechniqueProgressionEngine.h"
#include "systems/TownEngine.h"
#include "systems/QuestEngine.h"
#include "systems/TownPulseEngine.h"

#include <algorithm>
#include <string>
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

struct SparringSetup {
    bool valid{false};
    std::string townId;
    std::string arenaBuildingId;
    std::string trainerId;
    std::string trainerName;
    std::string fightingGroup;
    std::string styleId;
    int trainerStyleLevel{0};
    core::CombatAITier aiTier{core::CombatAITier::Trained};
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
    bool hasMount() const;
    double mountTravelFactor() const;
    // Best learned movement technique's travel factor (mastery-scaled,
    // leg-availability gated); 1.0 when none is usable.
    double movementTravelFactor() const;
    // Divine Sense cost of deliberately sustaining the best movement art
    // for a trip of the given minutes (0 when no art applies).
    double movementTravelDivineSenseCost(double minutes) const;
    // Real seconds per in-game minute while walking a transit leg (0 when
    // not in transit); used by the app's real-time clock pacing.
    double transitRealSecondsPerGameMinute() const;
    bool inTransit() const { return state_.transit.active; }
    bool hasLight() const;
    // NPC interaction (Phase N): dialogue topics, gifting, and queries.
    std::string talkToNpc(const std::string& npcId, const std::string& topic) const;
    bool giftToNpc(const std::string& npcId, const std::string& itemId, std::string& message);
    int hirePrice(const std::string& npcId) const;
    // NPC mind evaluation (Phase M): detailed hourly decisions + actions.
    void applyNpcMinds();
    void summarizeDistantNpcs();
    const core::Npc* findNpc(const std::string& npcId) const;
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
    void clearSparringSetup() { sparringSetup_ = SparringSetup{}; }
    // Training cap for a trainer/style pair. Returns 0 when the trainer does
    // not teach the style.
    int trainerStyleLevel(const std::string& trainerId, const std::string& styleId) const;
    const registry::CombatStyleTrainingOffer* trainerOffer(const std::string& trainerId,
                                                           const std::string& styleId) const;
    bool isActivityOfferedAt(const std::string& activityId, const std::string& buildingId,
                             const std::string& actorId,
                             const std::string& locationId = "") const;
    systems::CharacterGenerator generator() const { return systems::CharacterGenerator(data_, items_, balance_); }

    void beginNewGame(core::Character character, const std::string& worldTemplateId = "frontier",
                      bool masterMode = false, bool hardcoreMode = false);
    // Clear the live run before character creation so a new game cannot inherit
    // the previous run's world, NPCs, clock, activity, or events.
    void resetForNewGame();
    core::CommandResult execute(const core::Command& command);
    // Advances the in-game clock by whole hours, rolling complete days through
    // the normal day-advance path.
    void advanceHours(double hours, bool allowSleepDeprivationNap = true);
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

private:
    void advanceDay();
    double ambientForTown(const std::string& townId) const;
    double currentAmbientDensity() const;
    double currentElementalFactor() const;
    bool discoverTargetInfo(const std::string& kind, const std::string& targetId,
                            std::string& name, double& difficulty,
                            std::vector<std::string>& facts, double& targetScore) const;
    const registry::LocationDefinition* currentLocation() const;
    void advanceHoursStep(double hours, bool allowSleepDeprivationNap);
    bool sleepDeprived() const;
    bool maybeBeginSleepDeprivationNap(double hours);
    void ensureTownContent();
    void ensureInventoryInstances();
    core::Character makeProfileEnemy(const registry::EnemyProfileDefinition& profile,
                                     int tier, unsigned seed);
    void awardLootPile(const std::string& tableId, const std::string& sourceName,
                       const std::string& sourceKind);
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
    bool banditSuppressed(const std::string& townId) const;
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

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
    core::GameState state_;
    core::SeededRng rng_;
    systems::CultivationEngine cultivation_;
    systems::CombatEngine combat_;
    systems::DerivedStatsEngine derived_;
    systems::AttributeProgressionEngine progression_;
    systems::TechniqueProgressionEngine techniqueProgression_;
    systems::CombatStyleEngine combatStyleEngine_;
    systems::AffinityProgressionEngine affinityProgression_;
    systems::ActivityEngine activityEngine_;
    systems::EquipmentEngine equipmentEngine_;
    systems::InjuryEngine injuryEngine_;
    systems::NeedsEngine needsEngine_;
    systems::PerceptionEngine perceptionEngine_;
    systems::TownEngine townEngine_;
    systems::TownPulseEngine townPulseEngine_;
    systems::UtilitySkillEngine utilityEngine_;
    systems::NpcMindEngine mindEngine_;
    systems::QuestEngine questEngine_;
    systems::CraftingEngine craftingEngine_;
    systems::CraftingKnowledgeEngine craftingKnowledge_;
    std::vector<core::DomainEvent> events_;
    int unreadWorldEvents_{0};
    SparringSetup sparringSetup_;
    bool activityInterruptRequested_{false};
    bool traveling_{false};
    int lastMindHour_{-1};
    bool updateNpcExhaustion(core::Npc& npc);
    std::string activityInterruptReason_;
    int lastStarvationEventDay_{-1};
    int lastNpcLocationHour_{-1};
    int lootSaltCounter_{0};
    double sleepDeprivationCheckHours_{0.0};
    double worldClockSpeedMultiplier_{0.5};
    std::string savePath_;
    int saveSlot_{1};
    std::string status_;
};

} // namespace terra::app
