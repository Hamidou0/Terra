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

class GameDataRegistry {
public:
    bool load(const std::string& dataDirectory, std::string& error);

    const std::vector<AttributeDefinition>& attributes() const { return attributes_; }
    const std::vector<GradeDefinition>& grades() const { return grades_; }
    const std::vector<RaceDefinition>& races() const { return races_; }
    const std::vector<BackgroundDefinition>& backgrounds() const { return backgrounds_; }
    const std::vector<ElementDefinition>& elements() const { return elements_; }
    const SpiritualRootRules& spiritualRootRules() const { return spiritualRootRules_; }

private:
    std::vector<AttributeDefinition> attributes_;
    std::vector<GradeDefinition> grades_;
    std::vector<RaceDefinition> races_;
    std::vector<BackgroundDefinition> backgrounds_;
    std::vector<ElementDefinition> elements_;
    SpiritualRootRules spiritualRootRules_;
};

} // namespace terra::registry
