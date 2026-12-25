#include "CraftingRegistry.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>

namespace terra::registry {
namespace {
using json = nlohmann::json;

double number(const json& node, const char* key, double fallback) {
    if (!node.contains(key)) return fallback;
    if (!node.at(key).is_number()) throw std::runtime_error(std::string("Expected number for ") + key);
    return node.at(key).get<double>();
}

int integer(const json& node, const char* key, int fallback) {
    if (!node.contains(key)) return fallback;
    if (!node.at(key).is_number_integer()) throw std::runtime_error(std::string("Expected integer for ") + key);
    return node.at(key).get<int>();
}

std::string text(const json& node, const char* key, const std::string& fallback = {}) {
    if (!node.contains(key)) return fallback;
    if (!node.at(key).is_string()) throw std::runtime_error(std::string("Expected string for ") + key);
    return node.at(key).get<std::string>();
}

void requireObject(const json& node, const char* key) {
    if (!node.contains(key) || !node.at(key).is_object())
        throw std::runtime_error(std::string("Missing object: ") + key);
}

void requireArray(const json& node, const char* key) {
    if (!node.contains(key) || !node.at(key).is_array())
        throw std::runtime_error(std::string("Missing array: ") + key);
}

std::unordered_map<std::string, double> readMap(const json& node, const char* key,
                                                bool allowMissing = true) {
    std::unordered_map<std::string, double> result;
    if (!node.contains(key)) {
        if (allowMissing) return result;
        throw std::runtime_error(std::string("Missing map: ") + key);
    }
    if (!node.at(key).is_object()) throw std::runtime_error(std::string("Expected object: ") + key);
    for (const auto& [name, value] : node.at(key).items()) {
        if (!value.is_number()) throw std::runtime_error("Non-numeric map value: " + name);
        const double numeric = value.get<double>();
        if (!std::isfinite(numeric) || numeric < 0.0)
            throw std::runtime_error("Negative or non-finite map value: " + name);
        result[name] = numeric;
    }
    return result;
}

std::unordered_map<std::string, double> readSignedMap(const json& node, const char* key) {
    std::unordered_map<std::string, double> result;
    if (!node.contains(key)) return result;
    if (!node.at(key).is_object()) throw std::runtime_error(std::string("Expected object: ") + key);
    for (const auto& [name, value] : node.at(key).items()) {
        if (!value.is_number()) throw std::runtime_error("Non-numeric map value: " + name);
        const double numeric = value.get<double>();
        if (!std::isfinite(numeric)) throw std::runtime_error("Non-finite map value: " + name);
        result[name] = numeric;
    }
    return result;
}

std::vector<std::string> readStrings(const json& node, const char* key) {
    std::vector<std::string> result;
    if (!node.contains(key)) return result;
    if (!node.at(key).is_array()) throw std::runtime_error(std::string("Expected array: ") + key);
    for (const auto& value : node.at(key)) {
        if (!value.is_string()) throw std::runtime_error(std::string("Expected string in ") + key);
        result.push_back(value.get<std::string>());
    }
    return result;
}

void requireUnique(std::unordered_map<std::string, std::size_t>& index, const std::string& id,
                   const std::string& kind) {
    if (id.empty()) throw std::runtime_error("Empty " + kind + " id");
    if (!index.emplace(id, index.size()).second)
        throw std::runtime_error("Duplicate " + kind + " id: " + id);
}

core::QualityProfile readQuality(const json& node) {
    core::QualityProfile quality;
    quality.grade = text(node, "grade", "C");
    quality.purity = number(node, "purity", quality.purity);
    quality.maturity = number(node, "maturity", quality.maturity);
    quality.contamination = number(node, "contamination", quality.contamination);
    quality.moisture = number(node, "moisture", quality.moisture);
    quality.damage = number(node, "damage", quality.damage);
    quality.structuralIntegrity = number(node, "structuralIntegrity", quality.structuralIntegrity);
    quality.spiritualCoherence = number(node, "spiritualCoherence", quality.spiritualCoherence);
    static const std::set<std::string> grades{"D", "C", "B", "A", "S",
        "Poor", "Common", "Good", "Excellent", "Profound", "Heavenly"};
    if (!grades.contains(quality.grade)) throw std::runtime_error("Unknown quality grade: " + quality.grade);
    for (double value : {quality.purity, quality.maturity, quality.contamination, quality.moisture,
                         quality.damage, quality.structuralIntegrity, quality.spiritualCoherence}) {
        if (value < 0.0 || value > 1.0) throw std::runtime_error("Quality value outside 0..1");
    }
    return quality;
}

const json& readFile(const std::string& path, json& storage) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Unable to open crafting data: " + path);
    input >> storage;
    if (!storage.is_object()) throw std::runtime_error("Crafting data is not an object: " + path);
    if (storage.value("schemaVersion", 0) != 1)
        throw std::runtime_error("Unsupported crafting data schemaVersion: " + path);
    return storage;
}
} // namespace

bool CraftingRegistry::load(const std::string& dataDirectory, std::string& error) {
    try {
        const std::string root = dataDirectory + "/";

        json balanceJson;
        const auto& balanceRoot = readFile(root + "minigame_balance.json", balanceJson);
        balance_.evaluatorVersion = integer(balanceRoot, "evaluatorVersion", balance_.evaluatorVersion);
        const auto& conservation = balanceRoot.value("conservation", json::object());
        balance_.minimumBatchMass = number(conservation, "minimumBatchMass", balance_.minimumBatchMass);
        balance_.maximumBatchMass = number(conservation, "maximumBatchMass", balance_.maximumBatchMass);
        balance_.maximumBatchLots = number(conservation, "maximumBatchLots", balance_.maximumBatchLots);
        balance_.maximumTraitValue = number(conservation, "maximumTraitValue", balance_.maximumTraitValue);
        balance_.qualityBestInputBonus = number(conservation, "qualityBestInputBonus",
                                                balance_.qualityBestInputBonus);
        balance_.dangerousOvershootScale = number(conservation, "dangerousOvershootScale",
                                                  balance_.dangerousOvershootScale);
        balance_.catalystConsumptionFraction = number(conservation, "catalystConsumptionFraction",
                                                      balance_.catalystConsumptionFraction);
        balance_.repeatedOperationEfficiency = number(conservation, "repeatedOperationEfficiency",
                                                      balance_.repeatedOperationEfficiency);
        balance_.maximumRefinementBonus = number(conservation, "maximumRefinementBonus",
                                                 balance_.maximumRefinementBonus);
        const auto& output = balanceRoot.value("output", json::object());
        balance_.highFitThreshold = number(output, "highFitThreshold", balance_.highFitThreshold);
        balance_.mediumFitThreshold = number(output, "mediumFitThreshold", balance_.mediumFitThreshold);
        balance_.lowFitThreshold = number(output, "lowFitThreshold", balance_.lowFitThreshold);
        balance_.defectContaminationThreshold = number(output, "defectContaminationThreshold",
                                                        balance_.defectContaminationThreshold);
        balance_.defectVolatilityThreshold = number(output, "defectVolatilityThreshold",
                                                    balance_.defectVolatilityThreshold);
        const auto& alchemy = balanceRoot.value("alchemy", json::object());
        balance_.alchemyFailureThreshold = number(alchemy, "failureThreshold",
                                                  balance_.alchemyFailureThreshold);
        balance_.alchemyBaseDurationSeconds = number(alchemy, "durationSeconds",
                                                     balance_.alchemyBaseDurationSeconds);
        const auto& forging = balanceRoot.value("forging", json::object());
        balance_.forgingFailureThreshold = number(forging, "failureThreshold",
                                                  balance_.forgingFailureThreshold);
        balance_.forgingOverworkPenalty = number(forging, "overworkPenalty",
                                                 balance_.forgingOverworkPenalty);
        const auto& freeCraft = balanceRoot.value("freeCraft", json::object());
        balance_.freeCraftMatchThreshold = number(freeCraft, "matchThreshold",
                                                 balance_.freeCraftMatchThreshold);
        balance_.recipeEvolutionCrafts = integer(freeCraft, "recipeEvolutionCrafts",
                                                 balance_.recipeEvolutionCrafts);
        balance_.recipeEvolutionMaximumLevel = integer(freeCraft, "recipeEvolutionMaximumLevel",
                                                       balance_.recipeEvolutionMaximumLevel);
        balance_.insightFeedbackMinimum = integer(freeCraft, "insightFeedbackMinimum",
                                                  balance_.insightFeedbackMinimum);
        balance_.divineSenseFeedbackMinimum = integer(freeCraft, "divineSenseFeedbackMinimum",
                                                      balance_.divineSenseFeedbackMinimum);
        balance_.starterSchematicIds = readStrings(freeCraft, "starterSchematicIds");
        const auto& appraisal = balanceRoot.value("appraisal", json::object());
        balance_.appraisalBaseFee = number(appraisal, "baseFee", balance_.appraisalBaseFee);
        balance_.appraisalFeePerDifficulty = number(appraisal, "feePerDifficulty",
            balance_.appraisalFeePerDifficulty);
        balance_.appraisalMaterialBaseFee = number(appraisal, "materialBaseFee",
            balance_.appraisalMaterialBaseFee);
        balance_.appraisalMaterialFeePerTier = number(appraisal, "materialFeePerTier",
            balance_.appraisalMaterialFeePerTier);
        balance_.appraisalMaterialValueFraction = number(appraisal, "materialValueFraction",
            balance_.appraisalMaterialValueFraction);
        if (balance_.appraisalMaterialBaseFee < 0.0 || balance_.appraisalMaterialFeePerTier < 0.0 ||
            balance_.appraisalMaterialValueFraction < 0.0)
            throw std::runtime_error("Invalid material appraisal fee balance");
        const auto& autoCraft = balanceRoot.value("autoCraft", json::object());
        balance_.autoCraftSuccessesRequired = number(autoCraft, "successesRequired",
                                                     balance_.autoCraftSuccessesRequired);
        balance_.autoCraftEfficiencyBonus = number(autoCraft, "efficiencyBonus",
                                                   balance_.autoCraftEfficiencyBonus);
        balance_.autoCraftMaximumEfficiency = number(autoCraft, "maximumEfficiency",
                                                     balance_.autoCraftMaximumEfficiency);
        const auto& perception = balanceRoot.value("perception", json::object());
        balance_.insightPredictionBase = number(perception, "insightPredictionBase",
                                                balance_.insightPredictionBase);
        balance_.insightPredictionPerPoint = number(perception, "insightPredictionPerPoint",
                                                    balance_.insightPredictionPerPoint);
        balance_.insightMinimumRange = number(perception, "insightMinimumRange",
                                              balance_.insightMinimumRange);
        balance_.divineSenseRevealPerPoint = number(perception, "divineSenseRevealPerPoint",
                                                    balance_.divineSenseRevealPerPoint);
        balance_.divineSenseBindingPerPoint = number(perception, "divineSenseBindingPerPoint",
                                                     balance_.divineSenseBindingPerPoint);
        balance_.knownTags = readStrings(balanceRoot, "knownTags");
        balance_.knownRoles = readStrings(balanceRoot, "knownRoles");
        if (balance_.minimumBatchMass < 0.0 || balance_.maximumBatchMass < balance_.minimumBatchMass ||
            balance_.maximumBatchLots < 1.0 || balance_.maximumTraitValue <= 0.0 ||
            balance_.highFitThreshold > 1.0 || balance_.mediumFitThreshold > balance_.highFitThreshold ||
            balance_.lowFitThreshold > balance_.mediumFitThreshold ||
            balance_.alchemyFailureThreshold < 0.0 || balance_.alchemyFailureThreshold > 1.0 ||
            balance_.forgingFailureThreshold < 0.0 || balance_.forgingFailureThreshold > 1.0)
            throw std::runtime_error("Invalid crafting balance values");

        json traitsJson;
        const auto& traitsRoot = readFile(root + "material_traits.json", traitsJson);
        requireArray(traitsRoot, "traits");
        for (const auto& entry : traitsRoot.at("traits")) {
            core::TraitDefinition trait;
            trait.id = text(entry, "id");
            trait.name = text(entry, "name", trait.id);
            trait.description = text(entry, "description");
            trait.maximum = number(entry, "maximum", balance_.maximumTraitValue);
            trait.hidden = entry.value("hidden", false);
            if (trait.maximum <= 0.0) throw std::runtime_error("Invalid trait maximum: " + trait.id);
            requireUnique(traitIndex_, trait.id, "trait");
            traits_.push_back(std::move(trait));
        }
        if (traits_.empty()) throw std::runtime_error("Trait registry is empty");

        json tiersJson;
        const auto& tiersRoot = readFile(root + "material_tiers.json", tiersJson);
        requireArray(tiersRoot, "tiers");
        for (const auto& entry : tiersRoot.at("tiers")) {
            MaterialTierDefinition tier;
            tier.tier = integer(entry, "tier", -1);
            tier.realmId = text(entry, "realmId");
            tier.name = text(entry, "name", tier.realmId);
            tier.expectedAttribute = number(entry, "expectedAttribute", 5.0);
            tier.itemPower = number(entry, "itemPower", 1.0);
            tier.pricePower = number(entry, "pricePower", tier.itemPower);
            if (tier.tier < 0 || tier.realmId.empty() || tier.expectedAttribute <= 0.0 ||
                tier.itemPower <= 0.0 || tier.pricePower <= 0.0)
                throw std::runtime_error("Invalid material tier definition");
            if (std::any_of(materialTiers_.begin(), materialTiers_.end(),
                    [&tier](const auto& existing) { return existing.tier == tier.tier; }))
                throw std::runtime_error("Duplicate material tier: " + std::to_string(tier.tier));
            realmTierIndex_[tier.realmId] = tier.tier;
            materialTiers_.push_back(std::move(tier));
        }
        if (materialTiers_.empty()) throw std::runtime_error("Material tier registry is empty");
        std::sort(materialTiers_.begin(), materialTiers_.end(),
            [](const auto& left, const auto& right) { return left.tier < right.tier; });

        json knowledgeJson;
        const auto& knowledgeRoot = readFile(root + "knowledge_lists.json", knowledgeJson);
        requireArray(knowledgeRoot, "lists");
        for (const auto& entry : knowledgeRoot.at("lists")) {
            KnowledgeListDefinition list;
            list.id = text(entry, "id");
            list.name = text(entry, "name", list.id);
            list.categories = readStrings(entry, "categories");
            list.minimumTier = integer(entry, "minimumTier", 0);
            list.maximumTier = integer(entry, "maximumTier", 3);
            list.baseStudyHours = number(entry, "baseStudyHours", 480.0);
            list.requiredInsight = number(entry, "requiredInsight", 5.0);
            list.hiddenTraitDivineSense = number(entry, "hiddenTraitDivineSense", 2.0);
            if (list.id.empty() || list.categories.empty() || list.minimumTier < 0 ||
                list.maximumTier < list.minimumTier || list.baseStudyHours <= 0.0 ||
                list.requiredInsight <= 0.0)
                throw std::runtime_error("Invalid knowledge list definition: " + list.id);
            requireUnique(knowledgeListIndex_, list.id, "knowledge list");
            knowledgeLists_.push_back(std::move(list));
        }
        if (knowledgeLists_.empty()) throw std::runtime_error("Knowledge list registry is empty");

        json materialsJson;
        const auto& materialsRoot = readFile(root + "materials.json", materialsJson);
        requireArray(materialsRoot, "materials");
        for (const auto& entry : materialsRoot.at("materials")) {
            core::MaterialProfile material;
            material.id = text(entry, "id");
            material.name = text(entry, "name", material.id);
            material.category = text(entry, "category", "material");
            material.description = text(entry, "description");
            material.composition = readMap(entry, "composition", false);
            material.traits = readMap(entry, "traits");
            if (entry.contains("quality")) material.quality = readQuality(entry.at("quality"));
            material.potency = number(entry, "potency", material.potency);
            material.spiritualDensity = number(entry, "spiritualDensity", material.spiritualDensity);
            material.mass = number(entry, "mass", material.mass);
            material.unit = text(entry, "unit", material.unit);
            material.tags = readStrings(entry, "tags");
            material.roles = readStrings(entry, "roles");
            material.tier = integer(entry, "tier", material.tier);
            material.rarity = text(entry, "rarity", material.rarity);
            material.knowledgeListId = text(entry, "knowledgeListId", material.knowledgeListId);
            material.signatureLineage = text(entry, "signatureLineage", material.signatureLineage);
            if (material.knowledgeListId.empty()) {
                for (const auto& candidate : knowledgeLists_) {
                    if (material.tier < candidate.minimumTier ||
                        material.tier > candidate.maximumTier) continue;
                    if (std::find(candidate.categories.begin(), candidate.categories.end(),
                            material.category) == candidate.categories.end()) continue;
                    material.knowledgeListId = candidate.id;
                    break;
                }
                if (material.knowledgeListId.empty()) {
                    for (const auto& candidate : knowledgeLists_) {
                        if (material.tier >= candidate.minimumTier &&
                            material.tier <= candidate.maximumTier) {
                            material.knowledgeListId = candidate.id;
                            break;
                        }
                    }
                }
            }
            if (!knowledgeListIndex_.contains(material.knowledgeListId))
                throw std::runtime_error("Material references unknown knowledge list: " +
                    material.id + " -> " + material.knowledgeListId);
            const auto& knowledgeList = knowledgeLists_[knowledgeListIndex_.at(material.knowledgeListId)];
            if (material.tier < knowledgeList.minimumTier || material.tier > knowledgeList.maximumTier)
                throw std::runtime_error("Material tier is outside its knowledge list range: " +
                    material.id);
            if (material.composition.empty())
                throw std::runtime_error("Material has no composition: " + material.id);
            double compositionTotal = 0.0;
            for (const auto& [name, value] : material.composition) {
                if (value < 0.0) throw std::runtime_error("Negative composition in " + material.id);
                compositionTotal += value;
            }
            if (compositionTotal <= 0.0)
                throw std::runtime_error("Composition total must be positive: " + material.id);
            for (auto& [name, value] : material.composition) value /= compositionTotal;
            for (auto& [name, value] : material.traits) {
                if (!traitIndex_.contains(name))
                    throw std::runtime_error("Unknown trait '" + name + "' in material " + material.id);
                value = std::min(value, traits_[traitIndex_.at(name)].maximum);
            }
            if (material.potency < 0.0 || material.spiritualDensity < 0.0 || material.mass <= 0.0)
                throw std::runtime_error("Invalid material budget: " + material.id);
            for (const auto& tag : material.tags)
                if (!hasTag(tag)) throw std::runtime_error("Unknown tag '" + tag + "' in " + material.id);
            for (const auto& role : material.roles)
                if (!hasRole(role)) throw std::runtime_error("Unknown role '" + role + "' in " + material.id);
            requireUnique(materialIndex_, material.id, "material");
            materials_.push_back(std::move(material));
        }
        if (materials_.empty()) throw std::runtime_error("Material registry is empty");

        json interactionsJson;
        const auto& interactionsRoot = readFile(root + "trait_interactions.json", interactionsJson);
        requireArray(interactionsRoot, "interactions");
        std::unordered_map<std::string, std::size_t> interactionIds;
        for (const auto& entry : interactionsRoot.at("interactions")) {
            core::TraitInteractionDefinition interaction;
            interaction.id = text(entry, "id");
            interaction.name = text(entry, "name", interaction.id);
            interaction.firstTrait = text(entry, "firstTrait");
            interaction.secondTrait = text(entry, "secondTrait");
            interaction.firstThreshold = number(entry, "firstThreshold", interaction.firstThreshold);
            interaction.secondThreshold = number(entry, "secondThreshold", interaction.secondThreshold);
            interaction.channel = text(entry, "channel", interaction.channel);
            interaction.scale = number(entry, "scale", interaction.scale);
            interaction.consumesSecond = entry.value("consumesSecond", false);
            interaction.consumesTrait = text(entry, "consumesTrait", interaction.secondTrait);
            if (!traitIndex_.contains(interaction.firstTrait) || !traitIndex_.contains(interaction.secondTrait))
                throw std::runtime_error("Interaction references unknown trait: " + interaction.id);
            if (interaction.firstThreshold < 0.0 || interaction.secondThreshold < 0.0 || interaction.scale < 0.0)
                throw std::runtime_error("Invalid interaction thresholds: " + interaction.id);
            requireUnique(interactionIds, interaction.id, "interaction");
            interactions_.push_back(std::move(interaction));
        }

        json processesJson;
        const auto& processesRoot = readFile(root + "processes.json", processesJson);
        requireArray(processesRoot, "processes");
        for (const auto& entry : processesRoot.at("processes")) {
            core::ProcessDefinition process;
            process.id = text(entry, "id");
            process.name = text(entry, "name", process.id);
            process.domain = text(entry, "domain", "alchemy");
            process.timeHours = number(entry, "timeHours", process.timeHours);
            process.minimumAmount = number(entry, "minimumAmount", process.minimumAmount);
            process.maximumAmount = number(entry, "maximumAmount", process.maximumAmount);
            process.defaultAmount = number(entry, "defaultAmount", process.defaultAmount);
            process.attribute = text(entry, "attribute", process.attribute);
            process.skill = text(entry, "skill", process.skill);
            process.scoreWeights = readMap(entry, "scoreWeights");
            process.compositionChanges = readSignedMap(entry, "compositionChanges");
            process.traitChanges = readSignedMap(entry, "traitChanges");
            if (entry.contains("losses")) {
                const auto& losses = entry.at("losses");
                process.losses.massFraction = number(losses, "massFraction", 0.0);
                process.losses.potencyFraction = number(losses, "potencyFraction", 0.0);
                process.losses.spiritualFraction = number(losses, "spiritualFraction", 0.0);
            }
            process.byproducts = readStrings(entry, "byproducts");
            process.requiresAnyPrevious = readStrings(entry, "requiresAnyPrevious");
            process.kind = text(entry, "kind", process.kind);
            process.heat = entry.value("heat", false);
            process.refines = entry.value("refines", false);
            process.consumesCatalyst = entry.value("consumesCatalyst", false);
            process.volatileLossScale = number(entry, "volatileLossScale", process.volatileLossScale);
            if (process.domain != "alchemy" && process.domain != "forging")
                throw std::runtime_error("Unknown process domain: " + process.id);
            if (process.timeHours < 0.0) throw std::runtime_error("Negative process time: " + process.id);
            if (process.minimumAmount < 0.0 || process.maximumAmount <= process.minimumAmount ||
                process.defaultAmount < process.minimumAmount ||
                process.defaultAmount > process.maximumAmount)
                throw std::runtime_error("Invalid process amount range: " + process.id);
            if (process.losses.massFraction < 0.0 || process.losses.massFraction > 1.0 ||
                process.losses.potencyFraction < 0.0 || process.losses.potencyFraction > 1.0 ||
                process.losses.spiritualFraction < 0.0 || process.losses.spiritualFraction > 1.0)
                throw std::runtime_error("Invalid process losses: " + process.id);
            for (const auto& [traitId, value] : process.traitChanges) {
                (void)value;
                if (!traitIndex_.contains(traitId))
                    throw std::runtime_error("Process references unknown trait: " + process.id);
            }
            for (const auto& byproduct : process.byproducts)
                if (!materialIndex_.contains(byproduct))
                    throw std::runtime_error("Process references unknown byproduct: " + byproduct);
            requireUnique(processIndex_, process.id, "process");
            processes_.push_back(std::move(process));
        }
        // Resolve operation-order references after every process is known.
        for (const auto& process : processes_) {
            for (const auto& required : process.requiresAnyPrevious)
                if (!processIndex_.contains(required))
                    throw std::runtime_error("Process references unknown prior operation: " + required);
        }

        json familiesJson;
        const auto& familiesRoot = readFile(root + "output_families.json", familiesJson);
        requireArray(familiesRoot, "families");
        for (const auto& entry : familiesRoot.at("families")) {
            core::OutputFamilyDefinition family;
            family.id = text(entry, "id");
            family.name = text(entry, "name", family.id);
            family.category = text(entry, "category", "material");
            family.currency = core::currencyFromId(text(entry, "currency", "spirit_stones"));
            family.properties = readStrings(entry, "properties");
            family.maximumQualityBonus = number(entry, "maximumQualityBonus", family.maximumQualityBonus);
            family.baseDurability = number(entry, "baseDurability", family.baseDurability);
            family.stackable = entry.value("stackable", false);
            if (family.category.empty() || family.maximumQualityBonus < 0.0 || family.baseDurability < 0.0)
                throw std::runtime_error("Invalid output family: " + family.id);
            requireUnique(outputFamilyIndex_, family.id, "output family");
            outputFamilies_.push_back(std::move(family));
        }
        if (outputFamilies_.empty()) throw std::runtime_error("Output family registry is empty");

        json schematicsJson;
        const auto& schematicsRoot = readFile(root + "schematics.json", schematicsJson);
        requireArray(schematicsRoot, "schematics");
        for (const auto& entry : schematicsRoot.at("schematics")) {
            core::SchematicDefinition schematic;
            schematic.id = text(entry, "id");
            schematic.name = text(entry, "name", schematic.id);
            schematic.family = text(entry, "family");
            schematic.outputTemplate = text(entry, "outputTemplate");
            schematic.currency = core::currencyFromId(text(entry, "currency", "spirit_stones"));
            schematic.tier = integer(entry, "tier", schematic.tier);
            schematic.difficulty = number(entry, "difficulty", schematic.difficulty);
            schematic.requiredSkill = text(entry, "requiredSkill", schematic.requiredSkill);
            schematic.requiredLevel = integer(entry, "requiredLevel", schematic.requiredLevel);
            schematic.detailLevel = integer(entry, "detailLevel", schematic.detailLevel);
            schematic.revealsIngredients = entry.value("revealsIngredients",
                schematic.detailLevel >= 2);
            schematic.revealsOperationOrder = entry.value("revealsOperationOrder",
                schematic.detailLevel >= 1);
            schematic.revealsAmounts = entry.value("revealsAmounts",
                schematic.detailLevel >= 1);
            if (schematic.detailLevel < 0 || schematic.detailLevel > 2)
                throw std::runtime_error("Invalid schematic detail level: " + schematic.id);
            const auto readRanges = [](const json& node, const char* key) {
                std::unordered_map<std::string, core::Range> ranges;
                if (!node.contains(key)) return ranges;
                if (!node.at(key).is_object())
                    throw std::runtime_error(std::string("Expected range object: ") + key);
                for (const auto& [name, range] : node.at(key).items()) {
                    if (!range.is_array() || range.size() != 2)
                        throw std::runtime_error("Invalid range: " + name);
                    const double minimum = range[0].get<double>();
                    const double maximum = range[1].get<double>();
                    if (minimum < 0.0 || maximum < minimum)
                        throw std::runtime_error("Invalid range bounds: " + name);
                    ranges[name] = {minimum, maximum};
                }
                return ranges;
            };
            schematic.targetComposition = readRanges(entry, "targetComposition");
            schematic.targetTraits = readRanges(entry, "targetTraits");
            schematic.targetProperties = readRanges(entry, "targetProperties");
            schematic.targetOperationAmounts = readRanges(entry, "targetOperationAmounts");
            schematic.weights = readMap(entry, "weights");
            schematic.requiredSignatureLineages = readStrings(entry, "requiredSignatureLineages");
            for (const auto& lineage : schematic.requiredSignatureLineages)
                if (lineage.empty())
                    throw std::runtime_error("Empty required signature lineage: " + schematic.id);
            schematic.attributeRequirements = readMap(entry, "attributeRequirements");
            for (const auto& [attributeId, requirement] : schematic.attributeRequirements) {
                (void)attributeId;
                if (requirement <= 0.0)
                    throw std::runtime_error("Invalid schematic attribute requirement: " +
                        schematic.id);
            }
            for (const auto& [processId, range] : schematic.targetOperationAmounts) {
                (void)range;
                if (!processIndex_.contains(processId))
                    throw std::runtime_error("Schematic references unknown target process: " +
                        schematic.id + " -> " + processId);
            }
            if (!outputFamilyIndex_.contains(schematic.family))
                throw std::runtime_error("Schematic references unknown family: " + schematic.id);
            if (schematic.outputTemplate.empty())
                throw std::runtime_error("Schematic has no output template: " + schematic.id);
            if (schematic.difficulty < 0.0 || schematic.requiredLevel < 0 ||
                !materialTier(schematic.tier))
                throw std::runtime_error("Invalid schematic difficulty or tier: " + schematic.id);
            requireUnique(schematicIndex_, schematic.id, "schematic");
            schematics_.push_back(std::move(schematic));
        }
        if (schematics_.empty()) throw std::runtime_error("Schematic registry is empty");

        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

const core::MaterialProfile* CraftingRegistry::material(const std::string& id) const {
    const auto it = materialIndex_.find(id);
    return it == materialIndex_.end() ? nullptr : &materials_[it->second];
}

const core::ProcessDefinition* CraftingRegistry::process(const std::string& id) const {
    const auto it = processIndex_.find(id);
    return it == processIndex_.end() ? nullptr : &processes_[it->second];
}

const core::OutputFamilyDefinition* CraftingRegistry::outputFamily(const std::string& id) const {
    const auto it = outputFamilyIndex_.find(id);
    return it == outputFamilyIndex_.end() ? nullptr : &outputFamilies_[it->second];
}

const core::SchematicDefinition* CraftingRegistry::schematic(const std::string& id) const {
    const auto it = schematicIndex_.find(id);
    return it == schematicIndex_.end() ? nullptr : &schematics_[it->second];
}

const core::TraitDefinition* CraftingRegistry::trait(const std::string& id) const {
    const auto it = traitIndex_.find(id);
    return it == traitIndex_.end() ? nullptr : &traits_[it->second];
}

const MaterialTierDefinition* CraftingRegistry::materialTier(int tier) const {
    const auto it = std::find_if(materialTiers_.begin(), materialTiers_.end(),
        [tier](const auto& entry) { return entry.tier == tier; });
    return it == materialTiers_.end() ? nullptr : &*it;
}

const KnowledgeListDefinition* CraftingRegistry::knowledgeList(const std::string& id) const {
    const auto it = knowledgeListIndex_.find(id);
    return it == knowledgeListIndex_.end() ? nullptr : &knowledgeLists_[it->second];
}

const KnowledgeListDefinition* CraftingRegistry::knowledgeListForMaterial(
        const core::MaterialProfile& material) const {
    return knowledgeList(material.knowledgeListId);
}

int CraftingRegistry::realmTierFor(const std::string& realmId) const {
    const auto it = realmTierIndex_.find(realmId);
    return it == realmTierIndex_.end() ? 0 : it->second;
}

double CraftingRegistry::itemPower(int tier) const {
    const auto* definition = materialTier(tier);
    return definition ? definition->itemPower : 1.0;
}

double CraftingRegistry::pricePower(int tier) const {
    const auto* definition = materialTier(tier);
    return definition ? definition->pricePower : 1.0;
}

bool CraftingRegistry::hasTag(const std::string& id) const {
    return std::find(balance_.knownTags.begin(), balance_.knownTags.end(), id) !=
           balance_.knownTags.end();
}

bool CraftingRegistry::hasRole(const std::string& id) const {
    return std::find(balance_.knownRoles.begin(), balance_.knownRoles.end(), id) !=
           balance_.knownRoles.end();
}

bool CraftingRegistry::validateItemReferences(
        const std::unordered_map<std::string, std::string>& itemCategories,
        std::string& error) const {
    for (const auto& schematic : schematics_) {
        if (!itemCategories.contains(schematic.outputTemplate)) {
            error = "Schematic references unknown output item template: " + schematic.outputTemplate;
            return false;
        }
    }
    return true;
}

} // namespace terra::registry
