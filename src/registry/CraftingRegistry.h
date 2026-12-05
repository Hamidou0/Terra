#pragma once

#include "core/Crafting.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::registry {

struct CraftingBalance {
    int evaluatorVersion{1};
    double minimumBatchMass{0.001};
    double maximumBatchMass{1000.0};
    double maximumBatchLots{64.0};
    double minimumQuality{0.0};
    double maximumQuality{1.0};
    double processEfficiencyFloor{0.1};
    double maximumTraitValue{10.0};
    double qualityBestInputBonus{0.25};
    double dangerousOvershootScale{1.5};
    double highFitThreshold{0.75};
    double mediumFitThreshold{0.50};
    double lowFitThreshold{0.25};
    double defectContaminationThreshold{0.25};
    double defectVolatilityThreshold{5.0};
    double catalystConsumptionFraction{0.5};
    double repeatedOperationEfficiency{0.75};
    double maximumRefinementBonus{0.30};
    double alchemyFailureThreshold{0.5};
    double alchemyBaseDurationSeconds{8.0};
    double forgingFailureThreshold{0.5};
    double forgingOverworkPenalty{0.10};
    double autoCraftSuccessesRequired{10.0};
    double autoCraftEfficiencyBonus{0.05};
    double autoCraftMaximumEfficiency{0.25};
    double insightPredictionBase{0.35};
    double insightPredictionPerPoint{0.02};
    double insightMinimumRange{0.05};
    double divineSenseRevealPerPoint{0.10};
    double divineSenseBindingPerPoint{0.05};
    double freeCraftMatchThreshold{0.55};
    int recipeEvolutionCrafts{5};
    int recipeEvolutionMaximumLevel{2};
    int insightFeedbackMinimum{4};
    int divineSenseFeedbackMinimum{1};
    double appraisalBaseFee{5.0};
    double appraisalFeePerDifficulty{0.25};
    std::vector<std::string> starterSchematicIds;
    std::vector<std::string> knownTags;
    std::vector<std::string> knownRoles;
};

class CraftingRegistry {
public:
    bool load(const std::string& dataDirectory, std::string& error);

    const std::vector<core::MaterialProfile>& materials() const { return materials_; }
    const std::vector<core::TraitDefinition>& traits() const { return traits_; }
    const std::vector<core::TraitInteractionDefinition>& interactions() const { return interactions_; }
    const std::vector<core::ProcessDefinition>& processes() const { return processes_; }
    const std::vector<core::OutputFamilyDefinition>& outputFamilies() const { return outputFamilies_; }
    const std::vector<core::SchematicDefinition>& schematics() const { return schematics_; }
    const CraftingBalance& balance() const { return balance_; }

    const core::MaterialProfile* material(const std::string& id) const;
    const core::ProcessDefinition* process(const std::string& id) const;
    const core::OutputFamilyDefinition* outputFamily(const std::string& id) const;
    const core::SchematicDefinition* schematic(const std::string& id) const;
    const core::TraitDefinition* trait(const std::string& id) const;
    bool hasTag(const std::string& id) const;
    bool hasRole(const std::string& id) const;

    // Validates references that need the item catalog loaded separately.
    bool validateItemReferences(const std::unordered_map<std::string, std::string>& itemCategories,
                                std::string& error) const;

private:
    std::vector<core::MaterialProfile> materials_;
    std::vector<core::TraitDefinition> traits_;
    std::vector<core::TraitInteractionDefinition> interactions_;
    std::vector<core::ProcessDefinition> processes_;
    std::vector<core::OutputFamilyDefinition> outputFamilies_;
    std::vector<core::SchematicDefinition> schematics_;
    CraftingBalance balance_;
    std::unordered_map<std::string, std::size_t> materialIndex_;
    std::unordered_map<std::string, std::size_t> traitIndex_;
    std::unordered_map<std::string, std::size_t> processIndex_;
    std::unordered_map<std::string, std::size_t> outputFamilyIndex_;
    std::unordered_map<std::string, std::size_t> schematicIndex_;
};

} // namespace terra::registry
