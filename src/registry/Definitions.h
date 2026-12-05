#pragma once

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
    std::vector<RealmStageDefinition> stages;
};

struct MethodRequirements {
    std::unordered_map<std::string, double> attributes;
    std::vector<std::string> elements;
    std::vector<std::string> anatomyNodes;
};

struct MethodDefinition {
    std::string id;
    std::string name;
    std::string grade;
    std::string description;
    std::unordered_map<std::string, double> attributeGrowthMultipliers;
    double qiCapacityMultiplier{1.0};
    double qiRecoveryMultiplier{1.0};
    double lifespanMultiplier{1.0};
    MethodRequirements requirements;
    std::vector<std::string> tags;
};

struct TechniqueRequirements {
    std::unordered_map<std::string, double> attributes;
    std::vector<std::string> elements;
    std::vector<std::string> anatomyNodes;
};

struct TechniqueDefinition {
    std::string id;
    std::string name;
    std::string role; // offense, defense, training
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
    int rank{1};
    int maxLevel{10};
    // Attribute XP credited per hour of deliberate training. The same rates
    // apply to successful combat uses, which are credited as one hour each.
    // Keyed by core attribute ID.
    std::unordered_map<std::string, double> attributeXpPerHour;
    // Limb/soul-node dependencies for using the technique in combat. This is
    // separate from requirements.anatomyNodes, which are learning prerequisites.
    std::vector<std::string> combatAnatomyNodes;
    std::unordered_map<std::string, double> targetingBonuses;
    TechniqueRequirements requirements;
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
};

struct OrganizationTaskDefinition {
    std::string id;
    std::string name;
    std::string description;
    double service{};
    double reputation{};
    double contribution{};
    double loyalty{};
};

struct OrganizationDefinition {
    std::string id;
    std::string name;
    std::string type;
    std::string description;
    std::vector<RankDefinition> ranks;
    std::vector<OrganizationTaskDefinition> tasks;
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
    // weapon, unarmed, or elemental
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

struct ActivityDefinition {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    std::vector<std::string> attributeIds;
    // Attribute XP rates for one hour of this activity.
    std::unordered_map<std::string, double> attributeXpPerHour;
    double baseHours{1.0};
    double spiritStoneRewardPerHour{0.0};
    // Optional organization task credit, awarded only to members.
    std::string organizationId;
    double servicePerHour{0.0};
    double reputationPerHour{0.0};
    double contributionPerHour{0.0};
    double loyaltyPerHour{0.0};
};

struct RecipeIngredient {
    std::string itemId;
    int quantity{1};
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

struct TownBuildingDefinition {
    std::string id;
    std::string buildingId;
    std::string name;
    // general_store, armorer, weaponsmith, library, tavern, alchemist, training_arena,
    // farm, mission_hall
    std::string serviceType;
    std::string npcId;
    // Optional town-specific activity offer. Merged with the building definition's
    // serviceActivityIds.
    std::vector<std::string> activityIds;
    // Display metadata for training arenas.
    std::string fightingGroup;
    std::vector<std::string> stockItemIds;
    std::string mealItemId;
    double mealPrice{0.0};
    double mealHungerReduction{0.0};
    double lodgingPrice{0.0};
    int lodgingHours{8};
};

struct TownNpcDefinition {
    std::string id;
    std::string name;
    std::string occupation;
    std::vector<std::string> craftingDomains;
    std::vector<std::string> teachingKnowledgeLists;
    // Combat styles this NPC formally trains, mapped to the NPC's rank.
    std::unordered_map<std::string, int> combatStyleLevels;
    std::string fightingGroup;
    std::string combatAiTier{"trained"};
    // Activities this NPC personally offers, independent of their workplace.
    std::vector<std::string> offeredActivityIds;
    std::string buildingId;
    std::string homeId;
    int workStartHour{8};
    int workEndHour{20};
    std::string dialogue;
};

struct TownDefinition {
    std::string id;
    std::string name;
    std::string description;
    std::vector<TownBuildingDefinition> buildings;
    std::vector<TownNpcDefinition> npcs;
};

struct WorldTemplateDefinition {
    std::string id;
    std::string name;
    std::string description;
    int settlementCount{};
    std::vector<std::string> raceIds;
};

} // namespace terra::registry
