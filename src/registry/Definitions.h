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
    double baseSuccessChance{};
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
    std::string role; // offense, defense
    std::string description;
    std::string elementId;
    double qiCost{};
    double staminaCost{};
    double speed{1.0};
    double physicalDamage{};
    double soulDamage{};
    double physicalDefense{};
    double soulDefense{};
    int rank{1};
    int maxLevel{10};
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

struct ActivityDefinition {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    std::vector<std::string> attributeIds;
    double baseHours{1.0};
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

struct WorldTemplateDefinition {
    std::string id;
    std::string name;
    std::string description;
    int settlementCount{};
    std::vector<std::string> raceIds;
};

} // namespace terra::registry
