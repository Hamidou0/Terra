#pragma once

#include "core/Economy.h"

#include <array>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace terra::registry {

struct AttributeDefinition {
    std::string id;
    std::string name;
    double minimum{};
    double maximum{};
};

struct GradeDefinition {
    std::string id;
    int weight{};
    double growthMultiplier{};
    double maximumMultiplier{};
};

struct ElementDefinition {
    std::string id;
    std::string name;
    std::string category;
    std::string color;
    std::vector<std::string> counters;
    std::vector<std::string> synergies;
    std::vector<std::string> profoundMysteries;
};

struct AnatomyNodeDefinition {
    std::string id;
    std::string name;
    std::string category;
    double weight{1.0};
    bool soulNode{false};
    // Critical physical organs multiply into global Physical HP; non-critical
    // nodes contribute through a weighted body factor.
    bool critical{false};
    // Internal nodes are concealed from low-Insight observers.
    bool internal{false};
    // Protected organs become easier to hit only as the torso is damaged.
    bool protectedByTorso{false};
    // Auto-target score and per-node outgoing damage multiplier.
    double targetingFactor{1.0};
    double targetingDamageMultiplier{1.0};
    // Harder targets such as head/torso can be attempted with a low success
    // chance; failed attempts are redirected to an arm.
    double targetingHitChance{1.0};
    // Multiplies the attacker's effective speed when selecting this target.
    double targetingSpeedMultiplier{1.0};
    // Unique special functions (scaled by node condition in combat).
    double specialEvadeBonus{0.0};
    double specialParryBonus{0.0};
    double specialSoulDefenseBonus{0.0};
    // v5 anatomy: per-node base health/growth, secondary sensory parts, and
    // generic protected-child parent. protectedByTorso is retained as a
    // legacy alias populated from protectedBy == "torso".
    double baseHealth{50.0};
    double healthGrowthRate{0.004};
    bool secondary{false};
    bool dismemberable{false};
    std::string protectedBy;
    // Per-node defense/pool metadata. Defense allocation is a fraction of
    // the node's defense pool; values are independent and need not sum to 1.
    double defenseAllocation{-1.0};
    bool healthPool{true};
    bool targetable{true};
    bool meridianChannel{false};
    // Explicit vitality (0 is a defined value for blood) + blood-pool flag.
    double vitality{0.0};
    bool vitalityDefined{false};
    bool bloodNode{false};
    double baseMeridianQuality{1.0};
    std::unordered_map<std::string, double> effects;
};

struct SubraceDefinition {
    std::string id;
    std::string name;
    std::unordered_map<std::string, std::pair<double, double>> attributeRanges;
    // A shift above 1.0 biases that attribute's inherited grades upward.
    std::unordered_map<std::string, double> attributeGradeWeights;
    std::unordered_map<std::string, double> affinityGradeWeights;
    std::vector<std::string> extraAnatomyNodeIds;
    std::unordered_map<std::string, double> defenseAllocations;
    std::vector<std::string> senses;
    double movement{1.0};
};

struct RaceDefinition {
    std::string id;
    std::string name;
    int lifespanMinimum{};
    int lifespanMaximum{};
    std::vector<std::string> baselineAnatomyNodeIds;
    std::vector<std::string> incompatibleRaceIds;
    std::unordered_map<std::string, double> defenseAllocations;
    std::vector<SubraceDefinition> subraces;
};

struct BackgroundDefinition {
    std::string id;
    std::string name;
    std::string description;
    std::string upbringing;
    std::unordered_map<std::string, double> attributeBonuses;
    std::vector<std::string> connections;
    std::vector<std::string> startingItemIds;
    // Optional named kits/budgets resolved deterministically from the shared
    // catalog. Explicit startingItemIds always remain guaranteed overrides.
    std::vector<std::string> startingKitIds;
    std::string startingMethodId;
    std::string startingOrganizationId;
    std::string startingRankId;
};

struct SpiritualRootRules {
    std::vector<int> compositionWeights;
    double minimumValue{};
    double maximumValue{};
};

struct RealmStageDefinition {
    std::string id;
    std::string name;
    double qiThreshold{};
    double breakthroughQiCost{};
    // Multiplier applied to the previous breakthrough cost when entering this
    // stage from another stage in the same realm.
    double breakthroughCostMultiplier{2.0};
    double baseSuccessChance{};
    // Base difficulty (0-100) to enter this stage before accumulated penalties.
    double breakthroughDifficulty{};
    double smallAttributeGain{};
    double majorAttributeGain{};
    double baseAttributeShare{};
    bool requiresSpiritualRoot{};
};

struct RealmDefinition {
    std::string id;
    std::string name;
    std::string realmGroup;
    std::string description;
    // Multiplier applied to the previous breakthrough cost when entering this
    // realm from the preceding realm.
    double majorBreakthroughCostMultiplier{10.0};
    // Multiplies meditation Qi intake and passive Qi recovery while this realm
    // is the character's current realm. Minor-stage breakthroughs retain it.
    double qiGrowthMultiplier{1.0};
    // Permanent multiplier applied to base and method-tied core attributes
    // when entering this realm from the preceding realm.
    double coreAttributeMultiplier{1.0};
    // Law/Edict comprehension required to enter this realm (element id ->
    // required comprehension 0-100). Empty for low realms.
    std::unordered_map<std::string, double> lawRequirements;
    std::vector<RealmStageDefinition> stages;
};

struct MethodRequirements {
    std::unordered_map<std::string, double> attributes;
    std::vector<std::string> elements;
    std::vector<std::string> anatomyNodes;
    // Any of these race/subrace ids may practice the method (empty = any).
    std::vector<std::string> raceTags;
    std::string minimumRootGrade;
    double minimumRootValue{0.0};
    std::string minimumRealmId;
};

struct MethodDefinition {
    std::string id;
    std::string name;
    std::string grade;
    std::string description;
    // Optional content tier metadata (0-12); registry-only, not persisted.
    int tier{0};
    std::unordered_map<std::string, double> attributeGrowthMultipliers;
    // v4 gain multipliers: XP awards to named global attributes and named
    // body parts (soul parts validated/stored; applied from the soul phase).
    struct GainMultipliers {
        std::unordered_map<std::string, double> globalAttributes;
        std::unordered_map<std::string, double> bodyParts;
        std::unordered_map<std::string, double> soulParts;
    };
    GainMultipliers gainMultipliers;
    double qiCapacityMultiplier{1.0};
    double qiRecoveryMultiplier{1.0};
    double lifespanMultiplier{1.0};
    MethodRequirements requirements;
    std::vector<std::string> tags;
    double affinityTrainingMultiplier{1.0};
    double comprehensionMultiplier{1.0};
    std::vector<std::string> preferredElements;
    std::vector<std::string> opposedElements;
    std::vector<std::string> preferredTags;
    std::vector<std::string> opposedTags;
    std::vector<std::string> complementaryMethodIds;
    std::string flawText;
    // Environment response for biome-aware cultivation.
    std::unordered_map<std::string, double> biomeMultipliers;
    std::unordered_map<std::string, double> layerMultipliers;
    std::unordered_map<std::string, double> timeMultipliers;
    std::unordered_map<std::string, double> hazardPenalties;
    bool moonlightRequired{false};
    double qiSensitivity{1.0};
    double elementSensitivity{1.0};
    // Per-hazard resistance fraction (0..0.8): each active hazard is mitigated
    // independently, never aggregated across hazards.
    std::unordered_map<std::string, double> hazardResistances;
    // Sunlight / Yang / Yin response. Positive favours the condition, negative
    // is drained by it; values are multiplied against the local balance.
    double sunlightAffinity{0.0};
    double yangAffinity{0.0};
    double yinAffinity{0.0};
};

struct TechniqueRequirements {
    std::unordered_map<std::string, double> attributes;
    std::vector<std::string> elements;
    std::vector<std::string> anatomyNodes;
};

struct TechniqueDefinition {
    std::string id;
    std::string name;
    std::string role; // offense, defense, training, movement, exploration
    std::string description;
    std::string elementId;
    // Optional combat-style affinity. Weapon styles require the matching
    // weapon; elemental styles require a matching technique element.
    std::string combatStyleId;
    int requiredStyleLevel{0};
    double qiCost{};
    double staminaCost{};
    double speed{1.0};
    double physicalDamage{};
    double soulDamage{};
    double physicalDefense{};
    double soulDefense{};
    // Reaction techniques: parry/evade single-component ratings (base values;
    // combatSkill multiplies by mastery/rank/element/channel output factors).
    double physicalParry{};
    double soulParry{};
    double physicalEvade{};
    double soulEvade{};
    // guard | parry | evade for defensive techniques (empty on non-defense).
    std::string defenseKind;
    // Movement techniques (Phase M): travelSpeedFactor (<1) multiplies
    // travel minutes when this is the best learned movement art;
    // combatSpeedBonus adds to the combat skill's effective speed;
    // divineSenseCost is spent from the pool per combat use / travel leg.
    double travelSpeedFactor{1.0};
    double combatSpeedBonus{};
    // Bounded multiplier applied to combatant round speed when this is the
    // best usable movement art. 1.0 = no round-speed change.
    double combatSpeedFactor{1.0};
    // Classifier metric version: 1 keeps pre-expansion movement/training
    // formulas and baselines; 2 uses the tiered expansion rules.
    int powerMetricVersion{1};
    double divineSenseCost{};
    // Exploration actions (explicit scan/divine-sense path). World detection
    // channels are reserved for future visual/auditory/soul reveal.
    std::string explorationKind; // "divine_scan"
    double scanRadius{0.0};
    double scanPower{0.0};
    std::vector<std::string> revealChannels;
    // Realm/material tier of this technique (0 = Mortal, 1 = Qi Condensation,
    // 2 = Foundation, 3 = Golden Core, 4 = Nascent Soul, ...). `rank` above is
    // the per-technique mastery rank, not a realm tier.
    int tier{0};
    // Optional authored overrides for rare classification exceptions.
    std::string powerClassOverride;
    std::string powerBandOverride;
    int rank{1};
    int maxLevel{10};
    // Primary body part performing the skill (anatomy node id).
    std::string actuationNode;
    // Unarmed techniques are unavailable while a weapon fills the main hand.
    bool requiresFreeHand{false};
    // Attribute XP credited per hour of deliberate training. The same rates
    // apply to successful combat uses, which are credited as one hour each.
    // Keyed by core attribute ID.
    std::unordered_map<std::string, double> attributeXpPerHour;
    // v4 weighted part outputs: damage = base * (strengthShare*S +
    // dexterityShare*D) where S/D are weighted sums over listed parts only.
    // Multiplicative S*D is deferred for future legendary skills.
    std::unordered_map<std::string, double> strengthWeights;
    std::unordered_map<std::string, double> dexterityWeights;
    double strengthShare{0.0};
    double dexterityShare{0.0};
    // Reaction channel shares for physical Parry/Evade ratings. Perception
    // uses the Head's gated visual/auditory outputs; existing damage/defense
    // scaling continues to use strengthShare/dexterityShare only.
    double visualShare{0.0};
    double auditoryShare{0.0};
    // Soul-node weights for soul Parry/Evade ratings (e.g. {"soul_sea": 1.0}).
    std::unordered_map<std::string, double> soulWeights;
    // Physical-XP routing shares over anatomy parts (empty = even split).
    std::unordered_map<std::string, double> bodyXpShares;
    bool travelCapable{false};
    // Limb/soul-node dependencies for using the technique in combat. This is
    // separate from requirements.anatomyNodes, which are learning prerequisites.
    std::vector<std::string> combatAnatomyNodes;
    std::unordered_map<std::string, double> targetingBonuses;
    TechniqueRequirements requirements;
    // Combat-skill environment response. Terrain keys are biome ids; layers
    // are surface/cave/peak; time keys are dawn/day/dusk/night.
    std::unordered_map<std::string, double> terrainMultipliers;
    std::unordered_map<std::string, double> layerMultipliers;
    std::unordered_map<std::string, double> timeMultipliers;
    double sunlightAffinity{0.0};
    double yangAffinity{0.0};
    double yinAffinity{0.0};
    bool hasEnvironmentProfile{false};
    // Blood/toxin technique effects (v56).
    double bleedChance{0.0};
    double bleedAmount{0.0};
    std::string toxinType;
    double toxinChance{0.0};
    double toxinAmount{0.0};
    double bloodCostPercent{0.0};
    double bloodRestorePercent{0.0};
    double bloodDrainPercent{0.0};
};

struct ToxinTypeDefinition {
    std::string id;
    std::string name;
    std::string description;
    double bloodDamageRate{0.0};
    double naturalClearPerTick{0.0};
    std::string treatmentTag;
};

struct UtilitySkillDefinition {
    std::string id;
    std::string name;
    std::string description;
    std::string attribute;
    std::string resource;
    double baseCost{};
    double discoverWeight{1.0};
};

struct RankDefinition {
    std::string id;
    std::string name;
    double minimumContribution{};
    double minimumService{};
    double minimumReputation{};
    double minimumLoyalty{};
    // Tasks that must be completed before this rank can be awarded. Empty
    // means contribution/service/reputation thresholds are enough.
    std::vector<std::string> promotionTaskIds;
    // Rank perks.
    int dailyStipend{0};
    double shopDiscount{0.0};
    double trainingDiscount{0.0};
    std::vector<std::string> stockItemIds;
    // Optional named kit/budget merged with explicit rank stock milestones.
    std::string stockKitId;
    // Ordered kits unlocked at/below this rank (v53). Explicit stockItemIds
    // remain milestones; each rank adds its kit without removing prior stock.
    std::vector<std::string> stockKitIds;
    // One-time promotion kit(s) granted when this rank is first reached.
    std::vector<std::string> promotionKitIds;
};

struct OrganizationTaskDefinition {
    std::string id;
    std::string name;
    std::string description;
    // service, patrol, lecture, delivery, combat, investigation
    std::string kind{"service"};
    int hours{1};
    int requiredRank{0};
    int cooldownDays{1};
    bool promotionOnly{false};
    std::string activityId;
    double service{};
    double reputation{};
    double contribution{};
    double loyalty{};
};

struct OrganizationProjectDefinition {
    std::string id;
    std::string name;
    std::string description;
    // patrol, herb, recruit, trade, tournament, sabotage
    std::string kind{"service"};
    int durationDays{14};
    double targetProgress{20.0};
    double npcContribution{1.0};
    double playerContribution{5.0};
    double effectMagnitude{1.0};
    std::string effectKind;
};

struct OrganizationDefinition {
    std::string id;
    std::string name;
    std::string type;
    std::string description;
    bool invitationOnly{false};
    std::string headquartersTownId;
    std::string headquartersBuildingId;
    std::string inviteNpcId;
    double minimumInviteFavor{0.0};
    std::vector<std::string> rivalOrganizationIds;
    std::vector<RankDefinition> ranks;
    std::vector<OrganizationTaskDefinition> tasks;
    std::vector<OrganizationProjectDefinition> projects;
};

struct RelationshipStateDefinition {
    std::string id;
    std::string name;
    std::string description;
};

struct CombatStyleLevelDefinition {
    int level{0};
    std::string name;
    double experienceRequired{0.0};
};

struct CombatStyleBonusPerLevel {
    double damage{0.0};
    double speed{0.0};
    double physicalDefense{0.0};
    double soulDefense{0.0};
    double staminaCostReduction{0.0};
    double qiCostReduction{0.0};
};

struct CombatStyleUnlockDefinition {
    int level{0};
    std::string techniqueId;
    int learnCost{0};
};

struct CombatStyleDefinition {
    std::string id;
    std::string name;
    // weapon, unarmed, elemental, or blood
    std::string category;
    std::string description;
    // Required element for elemental styles. Empty for weapon/unarmed styles.
    std::string elementId;
    // Attribute XP credited per hour of style training.
    std::unordered_map<std::string, double> trainingXpPerHour;
    // Matching-element affinity XP credited per training hour.
    double affinityXpPerHour{0.0};
    CombatStyleBonusPerLevel bonusPerLevel;
    std::vector<CombatStyleLevelDefinition> levels;
    std::vector<CombatStyleUnlockDefinition> unlocks;
};

struct WeaponProfileDefinition {
    std::string id;
    std::string combatStyleId;
    double damageFactor{1.0};
    double speedFactor{1.0};
    double bleedChance{0.0};
    double bleedAmount{0.0};
    std::string toxinType;
    double toxinChance{0.0};
    double toxinAmount{0.0};
    double bloodSpellPower{0.0};
};

struct ActivityDefinition {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    std::vector<std::string> attributeIds;
    // Attribute XP rates for one hour of this activity.
    std::unordered_map<std::string, double> attributeXpPerHour;
    // Physical-XP routing shares over anatomy parts (empty = even split).
    std::unordered_map<std::string, double> bodyXpShares;
    double baseHours{1.0};
    // Daily labor ("daily") is one speed-scaled shift per day. A "contract"
    // job has fixed shift hours and pays a salary unaffected by speed.
    std::string jobType{"daily"};
    int shiftStartHour{8};
    int shiftEndHour{16};
    // Number of NPC slots for contract work. 0 means the job does not hire NPCs.
    int jobSlots{0};
    // Contract salary for one full shift. 0 derives it from goldRewardPerHour
    // and the shift length.
    double salaryPerShift{0.0};
    // Attribute that governs work speed for jobs. Empty falls back to the
    // first entry in attributeIds.
    std::string governingAttribute;
    // Jobs and civic work.
    bool jobBoard{false};
    // Gathering jobs supply resources and use the old realm-speed path. Kept
    // for reward/depletion logic; duration scaling now uses physical.
    bool gathering{false};
    // Manual/physical work: duration scales with physicalLaborSpeed
    // (realm speed divided by the hidden body-time factor). Mental/admin work
    // leaves this false and keeps its ordinary duration.
    bool physical{false};
    std::string jobClass{"mortal"};
    bool personalOnly{false};
    std::string employer;
    int minimumTownTier{0};
    double goldRewardPerHour{0.0};
    int completionGoldReward{0};
    int completionSpiritStoneReward{0};
    // Optional tool category whose equipped tool improves job pay.
    std::string toolCategory;
    double spiritStoneRewardPerHour{0.0};
    // Optional organization task credit, awarded only to members.
    std::string organizationId;
    double servicePerHour{0.0};
    double reputationPerHour{0.0};
    double contributionPerHour{0.0};
    double loyaltyPerHour{0.0};

    bool isJob() const { return jobBoard || category == "job"; }
};

struct FarmCropDefinition {
    // Harvested item id.
    std::string id;
    std::string name;
    std::string seedItemId;
    double baseGrowDays{12.0};
    double minAmbientQi{0.0};
    double baseYield{8.0};
    double seedReturnChance{0.30};
    double harvestFertilityCost{12.0};
    // Spring, summer, autumn, winter growth multipliers.
    std::array<double, 4> seasonGrowth{1.0, 1.0, 1.0, 1.0};
};

struct RecipeIngredient {
    std::string itemId;
    int quantity{1};
    // Optional ingredient pool selector (explicit itemId remains valid and
    // takes precedence when present): all tags required, any category,
    // inclusive tier range. -1 means unbounded.
    std::vector<std::string> tags;
    std::vector<std::string> categories;
    int tierMin{-1};
    int tierMax{-1};
};

struct RecipeDefinition {
    std::string id;
    std::string name;
    std::string category;
    std::string outputItemId;
    int outputQuantity{1};
    std::vector<RecipeIngredient> ingredients;
    double difficulty{1.0};
};

struct BuildingDefinition {
    std::string id;
    std::string name;
    std::string facilityType;
    std::string description;
    std::vector<std::string> serviceActivityIds;
};

// Physical-town layer: one door on a building or interior room. Access is
// public (open with the business), restricted (staff only), or private.
struct TownDoorDefinition {
    std::string id;
    // front, back, side, cellar, gate
    std::string kind{"front"};
    int lockLevel{0};
    std::string keyItemId;
    std::string access{"public"};
    int openHour{8};
    int closeHour{20};
    bool alarm{false};
};

// One searchable container inside an interior room (chest, strongbox, shelf).
struct InteriorContainerDefinition {
    std::string id;
    std::string name;
    int lockLevel{0};
    // Loot table rolled when opened; empty means no loot.
    std::string lootTableId;
    // Optional container profile id (cache, strongbox, rack, vault, ...).
    std::string containerProfileId;
    int gold{0};
};

// One room of a templated interior. Rooms are boxes on an interior grid and
// connect through the doors listed here.
struct InteriorRoomDefinition {
    std::string id;
    std::string name;
    // shopfront, storage, living, vault, office, cell, yard
    std::string kind{"shopfront"};
    int gridX{0};
    int gridY{0};
    int width{1};
    int height{1};
    std::vector<std::string> doorIds;
    std::vector<InteriorContainerDefinition> containers;
    std::vector<std::string> npcSlots;
};

// A reusable interior layout referenced by buildings (templated by service).
struct TownInteriorDefinition {
    std::string id;
    std::string name;
    std::vector<InteriorRoomDefinition> rooms;
};

// One cell of a town's schematic street grid.
struct TownMapCellDefinition {
    int gridX{0};
    int gridY{0};
    // street, building, gate, garden, dirt, water, plaza
    std::string kind{"street"};
    std::string buildingId;
};

struct TownBuildingDefinition {
    std::string id;
    std::string buildingId;
    std::string name;
    // general_store, armorer, weaponsmith, library, tavern, alchemist, training_arena,
    // farm, mission_hall, town_hall, clinic, exchange, spirit_vendor, market
    std::string serviceType;
    // Clinic doctor tier index (1 = Novice ... 5 = Grandmaster); unused by other services.
    int doctorTier{1};
    std::string npcId;
    // Organization whose headquarters or branch occupies this building.
    std::string organizationId;
    // Optional town-specific activity offer. Merged with the building definition's
    // serviceActivityIds.
    std::vector<std::string> activityIds;
    // Display metadata for training arenas.
    std::string fightingGroup;
    std::string marketClass{"public_mortal"};
    std::vector<core::Currency> acceptedCurrencies{core::Currency::Gold};
    // Item categories this merchant buys (empty = derive from serviceType).
    // sellPriceModifier <= 0 = derive by service type (general store pays least).
    std::vector<std::string> buyCategories;
    double sellPriceModifier{0.0};
    core::Currency mealCurrency{core::Currency::Gold};
    core::Currency lodgingCurrency{core::Currency::Gold};
    // Optional authored shop assortment profile override; empty = derive from
    // serviceType and marketClass.
    std::string shopProfileId;
    std::vector<std::string> stockItemIds;
    // Farm service grid size (ignored by non-farm buildings).
    int farmGridWidth{6};
    int farmGridHeight{4};
    std::string mealItemId;
    double mealPrice{0.0};
    double mealHungerReduction{0.0};
    double lodgingPrice{0.0};
    int lodgingHours{8};
    // Physical-town placement and access.
    int gridX{0};
    int gridY{0};
    int width{1};
    int height{1};
    std::string exteriorKind;
    std::string access{"public"};
    int openHour{8};
    int closeHour{20};
    std::string interiorId;
    std::vector<TownDoorDefinition> doors;
};

struct CombatStyleTrainingOffer {
    std::string styleId;
    int maximumRank{0};
    core::Currency trainingCurrency{core::Currency::Gold};
    int trainingCostPerHour{0};
    core::Currency lessonCurrency{core::Currency::Gold};
    int baseLessonCost{0};
    std::unordered_map<std::string, int> techniqueLessonCosts;
};

struct MethodOfferDefinition {
    std::string methodId;
    std::string quality{"Common"};
    int price{0};
    core::Currency currency{core::Currency::Gold};
    int minimumFavor{0};
};

// Direct teaching offer for a style-less technique. Style-gated techniques
// remain exclusively on the existing combatStyleOffers path.
struct TechniqueOfferDefinition {
    std::string techniqueId;
    int price{0};
    core::Currency currency{core::Currency::Gold};
    int minimumFavor{0};
};

struct TownNpcDefinition {
    std::string id;
    std::string name;
    std::string occupation;
    std::vector<std::string> craftingDomains;
    std::vector<std::string> teachingKnowledgeLists;
    // Combat styles this NPC formally trains, mapped to the NPC's rank.
    std::unordered_map<std::string, int> combatStyleLevels;
    // Demonic-tainted: corpse yields demonic blood on harvest.
    bool demonicBlood{false};
    // Explicit per-style training offers. These are the source of truth for
    // trainer currency, rank cap, and lesson costs.
    std::vector<CombatStyleTrainingOffer> combatStyleOffers;
    std::string fightingGroup;
    std::string combatAiTier{"trained"};
    int realmTier{0};
    // Activities this NPC personally offers, independent of their workplace.
    std::vector<std::string> offeredActivityIds;
    // Cultivation methods this NPC will teach for favor and payment.
    std::vector<MethodOfferDefinition> methodOffers;
    // Style-less techniques this NPC teaches directly for favor and payment.
    std::vector<TechniqueOfferDefinition> techniqueOffers;
    std::string buildingId;
    std::string homeId;
    int workStartHour{8};
    int workEndHour{20};
    std::string dialogue;
    // Optional authored personality drive override (empty = derive from occupation).
    std::string drive;
    // Optional item budget for generated loadouts; empty = derive from role.
    std::string itemBudgetId;
    // Optional faction/role uniform profile id (data/uniform_profiles.json).
    std::string uniformProfileId;
};

struct TownExchangeDefinition {
    bool enabled{false};
    double buyPremium{0.10};
    double sellDiscount{0.10};
    int spiritStoneStock{0};
    int goldReserve{0};
    int restockDays{7};
};

struct TownTierDefinition {
    std::string id;
    std::string name;
    std::string description;
    int populationMinimum{0};
    int populationMaximum{0};
    double ambientQi{1.0};
    // none, scarce, abundant
    std::string spiritStoneAccess{"none"};
    int commonItemTierCap{0};
    int rareItemTierCap{0};
    int materialTierCap{0};
    std::vector<std::string> allowedServiceTypes;
    std::vector<std::string> allowedStyleCategories;
    int maxStyleRank{0};
    int maxElementalStyleRank{0};
    int maxPrivateCultivatorVendors{0};
    int maxPersonalCultivatorJobs{0};
    int maxCultivatorTrainers{0};
    double priceMultiplier{1.0};
    double stockMultiplier{1.0};
    int restockDays{7};
    TownExchangeDefinition exchange;
};

// Background populace (data/populace.json): lightweight townsfolk roles that
// are generated deterministically per town and never persisted as full NPCs.
struct PopulaceRoleDefinition {
    std::string id;
    std::string occupation;
    std::vector<std::string> workplaceServices;
    int workStartHour{8};
    int workEndHour{16};
    std::string leisureHint{"plaza"};
    int wealthMin{0};
    int wealthMax{0};
    std::string lootTableId;
    // "auto" = an organization present in the town, "" = none, else org id.
    std::string organizationPolicy;
    int realmTier{0};
    std::unordered_map<std::string, int> combatStyleLevels;
    std::string combatAiTier{"common"};
    std::vector<std::string> dialogueLines;
    // Optional item budget for generated background-NPC loadouts.
    std::string itemBudgetId;
    // Optional faction/role uniform profile id.
    std::string uniformProfileId;
};

struct PopulaceTownOverride {
    std::unordered_map<std::string, int> counts;
    std::unordered_map<std::string, std::string> organizations;
};

struct PopulaceDefinition {
    std::vector<std::string> givenNames;
    std::vector<std::string> surnames;
    std::vector<std::string> epithets;
    std::vector<PopulaceRoleDefinition> roles;
    std::unordered_map<std::string, std::unordered_map<std::string, int>> tierDefaults;
    std::unordered_map<std::string, PopulaceTownOverride> townOverrides;
};

struct TownDefinition {
    std::string id;
    std::string name;
    std::string description;
    std::string tierId;
    int population{0};
    std::string wealthLevel{"modest"};
    std::string securityLevel{"militia"};
    double ambientQi{1.0};
    // Optional biome id steering generated-layout filler (arid families fill
    // with dirt instead of garden). Empty = verdant default.
    std::string layoutBiome;
    std::vector<std::string> jobBoardActivityIds;
    std::unordered_map<std::string, int> travelHours;
    // Teleport formation pad present (Phase I): paid/member/token travel.
    bool hasFormation{false};
    int mapGX{-1};
    int mapGY{-1};
    // In-town schematic grid (physical towns). Cells default to street; the
    // loader generates a layout when no explicit map is authored.
    int mapWidth{20};
    int mapHeight{14};
    std::vector<TownMapCellDefinition> mapCells;
    std::vector<TownBuildingDefinition> buildings;
    std::vector<TownNpcDefinition> npcs;
};

struct ResourceNodeDefinition {
    std::string itemId;
    std::string attribute{"insight"};
    double abundance{1.0};
    std::string toolCategory;
    double danger{0.0};
    bool hive{false};
    // v53 ecology metadata.
    bool hidden{false};
    int minDivineSense{0};
    int toolTierMin{0};
    std::string poolId;
};

struct LocationDefinition {
    std::string id;
    std::string name;
    std::string townId;
    std::string kind;
    // Optional building this spot belongs to (herb gardens stay in town).
    std::string buildingId;
    double ambientQi{1.0};
    std::unordered_map<std::string, double> elementalLean;
    int travelHours{1};
    int travelMinutes{0}; // 0 = derive from travelHours
    std::string routeToTownId; // waystations: the town the road continues to
    std::vector<std::string> activities;
    std::vector<ResourceNodeDefinition> resources;
    // Optional explicit gathering pool ids for this location; when empty the
    // resolver matches pools by environment tags.
    std::vector<std::string> gatherPoolIds;
};

// Data-driven terrain hazard (data/terrain_hazards.json). Exposure effects
// describe direct burn integrity damage and/or toxin load applied once per
// 10-minute tick; all runtime tuning stays in data, never in engine code.
struct HazardEffectDefinition {
    std::string kind;                    // burn | toxin
    std::string target{"all_anatomy"};   // all_anatomy | torso | node id
    std::string injuryType{"environmental_burn"};
    std::string toxinType;               // toxin_types.json id for toxin effects
    double basePerTick{0.0};             // burn integrity damage per tick
    double baseLoadPerTick{0.0};         // toxin load per tick
};

struct HazardDefinition {
    std::string id;
    std::string name;
    std::string category{"environmental"}; // burn | toxin | mixed | environmental
    std::vector<HazardEffectDefinition> effects;
    double referenceQi{0.6};
    double qiExponent{1.15};
    double minQiMultiplier{0.35};
    double maxQiMultiplier{2.5};
    double minEntryTickFraction{1.0};
    bool appliesWhileStanding{true};
    bool appliesOnTraversal{true};
};

// Fantasy biome used by the regional world map and generated local wilds.
struct BiomeDefinition {
    std::string id;
    std::string name;
    std::string family{"verdant"};   // verdant, water, earth, sky, volcanic, blight, arcane, cave, peak
    std::string layer{"surface"};    // surface, cave, peak
    std::string attunement;          // verdant, tidal, geomantic, cavern, volcanic, celestial, dream, umbral
    double qiMinimum{0.1};
    double qiMaximum{0.5};
    std::unordered_map<std::string, double> elements;
    // Town-region weights. Zero/absent means the biome is not selected there.
    std::unordered_map<std::string, double> regionWeights;
    std::vector<std::string> resources;
    std::vector<std::string> gatherPoolIds;
    std::vector<std::string> hazards;
    std::string caveBiome;
    std::string peakBiome;
    bool caveAccess{false};
    bool peakAccess{false};
    bool walkable{true};
    bool rare{false};
    // Surface terrain carries a continuous, walk-blocking river corridor
    // (River Meadows and any future river-biome configured the same way).
    bool river{false};
    int travelMinutes{20};
    int rarityWeight{1};
    // Cosmological lean 0..1. Surface biomes derive these from elements when
    // omitted; caves and peaks adjust them for their layer.
    double yin{0.5};
    double yang{0.5};
};

struct QuestObjectiveDefinition {
    std::string type; // activity, gather_item, deliver_item, travel, tournament_win, reach_realm
    std::string activityId;
    std::string itemId;
    std::string townId;
    int count{1};
};

struct QuestRewardDefinition {
    int gold{0};
    int spiritStones{0};
    std::string itemId;
    int itemQuantity{0};
    // Optional reward kit/pool; explicit itemId stays a pinned override.
    std::string kitId;
    std::string organizationId;
    double service{0.0};
    double reputation{0.0};
    double contribution{0.0};
    double loyalty{0.0};
    std::string favorNpcId;
    int favor{0};
};

struct QuestDefinition {
    std::string id;
    std::string name;
    std::string description;
    std::string giverNpcId;
    std::string requiredQuestId;
    std::string requiredOrganizationId;
    int requiredRealmTier{0};
    int requiredFavor{0};
    std::vector<QuestObjectiveDefinition> objectives;
    QuestRewardDefinition rewards;
    bool repeatable{false};
    int expiresDays{0};
};

struct PropertyDefinition {
    std::string id;
    std::string name;
    std::string townId;
    std::string kind; // house or land
    int price{0};
    core::Currency currency{core::Currency::Gold};
    std::string description;
    int rentPrice{0};
    int rentDays{30};
    double bedQuality{1.0};     // home-sleep fatigue recovery multiplier
    int storageCapacity{0};     // 0 = unlimited
    int cauldronTier{-1};       // included fixture tier, -1 = none
    int forgeTier{-1};
    bool garden{false};
    // Stable lot ordering for town properties. Zero = sort by property id.
    int townLotIndex{0};
    // Land parcel size class (small, medium, large); empty uses defaults.
    std::string landSize;
};

struct FacilityDefinition {
    std::string id;
    std::string name;
    std::string description;
    std::string requiredKind{"any"};
    int buildDays{1};
    int price{0};
    core::Currency currency{core::Currency::Gold};
    // Upgradeable home facilities. Grade 1 is the freshly built state.
    int maxGrade{1};
    int upgradePrice{0};
    core::Currency upgradeCurrency{core::Currency::Gold};
    // Multiplier added to practice gains per grade (home gym etc.).
    double trainingBonusPerGrade{0.0};
    // Small per-hour upkeep charged while practicing at the facility.
    int trainingCostPerHour{0};
};

struct EnemyProfileDefinition {
    std::string id;
    std::string name;
    std::string kind; // bandit, beast, rogue_cultivator, guardian
    int tierMin{0};
    int tierMax{0};
    double attributeScale{1.0};
    std::vector<std::string> techniqueIds;
    // Demonic-tainted profile (data marker for demonic blood sources).
    bool demonicBlood{false};
    std::string lootTableId;
    // Optional item budget used for generated gear/techniques (empty = derive
    // from kind, faction and clamped realm tier).
    std::string itemBudgetId;
};

struct LootRollDefinition {
    std::string itemId;
    std::string category;
    int tier{-1};
    double chance{1.0};
    int minQty{1};
    int maxQty{1};
    std::string currency;
    int currencyMin{0};
    int currencyMax{0};
};

struct LootTableDefinition {
    std::string id;
    std::vector<LootRollDefinition> rolls;
    // Optional item budget for category rolls (tier/band/currency/value gates).
    std::string itemBudgetId;
    // Optional container profile (chest, strongbox, cache, vault, rack...).
    std::string containerProfileId;
    // Tier context for container/site tables (-1 = derive from caller/site).
    int tier{-1};
};

struct HiddenSiteTemplateDefinition {
    std::string id;
    std::string name;
    std::string kind; // cave, ruin, camp
    std::vector<std::string> parentKinds;
    int minTier{0};
    int maxTier{4};
    int depthMin{2};
    int depthMax{4};
    std::string guardianProfileId;
    std::string lootTableId;
    std::string chestTableId;
    double ancientChance{0.0};
    int respawnDays{14};
};

struct AnimalDefinition {
    std::string id;
    std::string name;
    std::string kind; // prey, beast, spirit_beast, farm
    std::vector<std::string> habitats;
    double minAmbient{0.0};
    double huntChance{0.4};
    double fleeChance{0.0};
    double aggression{0.5};
    int packMin{1};
    int packMax{1};
    std::string profileId;
    int tier{0};
    bool farmable{false};
    std::string meatItemId;
    std::string produceItemId;
    int produceDays{0};
    int growDays{0};
    int capacityCost{1};
    std::string feedItemId;
    int price{0};
    std::string currency{"gold"};
    int breedDays{0};
    // Map marker texture (empty = track-only species, never a map actor).
    std::string sprite;
    // RGB multiplier baked into spirit-variant sprites at import time.
    std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
    std::string description;
    double seasonSpring{1.0};
    double seasonSummer{1.0};
    double seasonAutumn{1.0};
    double seasonWinter{1.0};
};

struct CookingIngredient {
    std::string itemId;
    int quantity{1};
    // Optional ingredient pool selector; same semantics as RecipeIngredient.
    std::vector<std::string> tags;
    std::vector<std::string> categories;
    int tierMin{-1};
    int tierMax{-1};
};

struct CookingRecipeDefinition {
    std::string id;
    std::string name;
    std::string outputItemId;
    int outputQty{1};
    int minutes{20};
    std::string station{"any"}; // any, campfire, kitchen
    int requiredCookingLevel{0};
    std::vector<CookingIngredient> inputs;
    std::string buffId;
    double buffHours{0.0};
    double cultivationMultiplier{1.0};
    double sleepRecoveryBonus{0.0};
    double hungerRateMultiplier{1.0};
};

// A repeatable town-board quest template. Objectives refer to authored
// activity/item/town/realm ids; rewards and chains use the shared kit system.
struct QuestTemplateDefinition {
    std::string id;
    std::string name;
    std::string description;
    // deliver_item, gather_item, activity, travel, reach_realm, clear_site,
    // escort, tournament_win
    std::string objectiveType{"gather_item"};
    std::string targetId;
    int requiredCount{1};
    int requiredRealmTier{0};
    int requiredFavor{0};
    int gold{0};
    int favor{0};
    std::string favorNpcId;
    std::string kitId;
    int expiresDays{7};
    std::string chainNextTemplateId;
    int expiryFavorPenalty{0};
    int minTownTier{0};
    int maxTownTier{12};
    bool repeatable{true};
};

// Uniform profile: permitted apparel/armor styles and tags selected through
// ItemCatalog with a shared item budget.
struct UniformProfileDefinition {
    std::string id;
    std::string name;
    std::string itemBudgetId;
    std::vector<std::string> categories;
    std::vector<std::string> requiredTags;
    std::vector<std::string> excludedIds;
    int count{2};
};

struct WorldTemplateDefinition {
    std::string id;
    std::string name;
    std::string description;
    int settlementCount{};
    std::vector<std::string> raceIds;
};

} // namespace terra::registry
