#pragma once

#include <string>
#include <unordered_map>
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

struct SubraceDefinition {
    std::string id;
    std::string name;
    std::unordered_map<std::string, std::pair<double, double>> attributeRanges;
    std::unordered_map<std::string, double> affinityGradeWeights;
};

struct RaceDefinition {
    std::string id;
    std::string name;
    int lifespanMinimum{};
    int lifespanMaximum{};
    std::vector<SubraceDefinition> subraces;
};

struct BackgroundDefinition {
    std::string id;
    std::string name;
    std::string description;
    std::unordered_map<std::string, double> attributeBonuses;
};

struct ElementDefinition {
    std::string id;
    std::string name;
    std::string category;
    std::string color;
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

class GameDataRegistry {
public:
    bool load(const std::string& dataDirectory, std::string& error);

    const std::vector<AttributeDefinition>& attributes() const { return attributes_; }
    const std::vector<GradeDefinition>& grades() const { return grades_; }
    const std::vector<RaceDefinition>& races() const { return races_; }
    const std::vector<BackgroundDefinition>& backgrounds() const { return backgrounds_; }
    const std::vector<ElementDefinition>& elements() const { return elements_; }
    const SpiritualRootRules& spiritualRootRules() const { return spiritualRootRules_; }
    const std::vector<RealmDefinition>& realms() const { return realms_; }

private:
    std::vector<AttributeDefinition> attributes_;
    std::vector<GradeDefinition> grades_;
    std::vector<RaceDefinition> races_;
    std::vector<BackgroundDefinition> backgrounds_;
    std::vector<ElementDefinition> elements_;
    SpiritualRootRules spiritualRootRules_;
    std::vector<RealmDefinition> realms_;
};

} // namespace terra::registry
