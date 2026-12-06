#include "ItemRegistry.h"

#include <fstream>
#include <nlohmann/json.hpp>

namespace terra::registry {

bool ItemRegistry::load(const std::string& path, std::string& error) {
    try {
        std::ifstream input(path);
        if (!input) throw std::runtime_error("Unable to open item bank: " + path);
        nlohmann::json root;
        input >> root;
        if (root.value("schemaVersion", 0) != 1) throw std::runtime_error("Unsupported item bank schemaVersion");
        std::unordered_map<std::string, terra::core::ItemDefinition> loaded;
        for (const auto& entry : root.at("items")) {
            terra::core::ItemDefinition item;
            item.id = entry.at("id").get<std::string>();
            item.name = entry.at("name").get<std::string>();
            item.category = entry.at("category").get<std::string>();
            item.description = entry.at("description").get<std::string>();
            item.stackLimit = entry.value("stackLimit", 1);
            item.weight = entry.value("weight", 0.0);
            item.value = entry.value("value", 0);
            item.currency = terra::core::currencyFromId(
                entry.value("currency", std::string{"gold"}));
            item.tier = entry.value("tier", 0);
            item.toolCategory = entry.value("toolCategory", std::string{});
            item.toolPower = entry.value("toolPower", 1.0);
            item.toolWearPerHour = entry.value("toolWearPerHour", 1);
            item.rarity = entry.value("rarity", std::string{"common"});
            item.studyHours = entry.value("studyHours", 0.0);
            if (entry.contains("knowledgeListIds"))
                item.knowledgeListIds = entry.at("knowledgeListIds").get<std::vector<std::string>>();
            item.grantedSkillId = entry.value("grantedSkillId", std::string{});
            item.grantedMethodId = entry.value("grantedMethodId", std::string{});
            item.sourceQuality = entry.value("sourceQuality", std::string{});
            item.rootMutation = entry.value("rootMutation", std::string{});
            item.rootMutationValue = entry.value("rootMutationValue", 0.0);
            item.attachedSkillId = entry.value("attachedSkillId", std::string{});
            item.runeSlots = entry.value("runeSlots", 0);
            item.scalingAttribute = entry.value("scalingAttribute", std::string{});
            item.scalingPerPoint = entry.value("scalingPerPoint", 0.0);
            item.skillRole = entry.value("skillRole", std::string{});
            item.breakthroughDifficultyReduction = entry.value("breakthroughDifficultyReduction", 0.0);
            item.magical = entry.value("magical", false);
            item.elementId = entry.value("elementId", std::string{});
            item.combatStyleId = entry.value("combatStyleId", std::string{});
            item.physicalDamage = entry.value("physicalDamage", 0.0);
            item.soulDamage = entry.value("soulDamage", 0.0);
            item.physicalReductionPercent = entry.value("physicalReductionPercent", 0.0);
            item.soulReductionPercent = entry.value("soulReductionPercent", 0.0);
            item.absorptionCap = entry.value("absorptionCap", 0.0);
            item.maximumDurability = entry.value("maximumDurability", 100);
            item.hungerReduction = entry.value("hungerReduction", 0.0);
            if (entry.contains("equipmentSlots")) {
                for (const auto& slot : entry.at("equipmentSlots"))
                    item.equipmentSlots.push_back(slot.get<std::string>());
            }
            if (entry.contains("requirements")) {
                for (const auto& [attributeId, value] : entry.at("requirements").items())
                    item.attributeRequirements[attributeId] = value.get<double>();
            }
            if (entry.contains("requiredAnatomy")) {
                for (const auto& node : entry.at("requiredAnatomy"))
                    item.requiredAnatomy.push_back(node.get<std::string>());
            }
            item.twoHanded = entry.value("twoHanded", false);
            item.craftingFamily = entry.value("craftingFamily", std::string{});
            item.baseQualityGrade = entry.value("baseQualityGrade", std::string{"C"});
            item.craftable = entry.value("craftable", false);
            item.durationHours = entry.value("durationHours", 0.0);
            if (entry.contains("schematicIds"))
                item.schematicIds = entry.at("schematicIds").get<std::vector<std::string>>();
            if (entry.contains("effectTags"))
                item.effectTags = entry.at("effectTags").get<std::vector<std::string>>();
            if (entry.contains("baseProperties"))
                item.baseProperties = entry.at("baseProperties").get<std::unordered_map<std::string, double>>();
            if (item.id.empty() || item.name.empty() || item.stackLimit <= 0 || item.weight < 0.0 || item.value < 0 ||
                item.breakthroughDifficultyReduction < 0.0 || item.physicalDamage < 0.0 ||
                item.soulDamage < 0.0 || item.physicalReductionPercent < 0.0 ||
                item.soulReductionPercent < 0.0 || item.absorptionCap < 0.0 ||
                item.maximumDurability <= 0 || item.hungerReduction < 0.0 ||
                item.runeSlots < 0 || item.scalingPerPoint < 0.0 ||
                item.toolPower < 0.0 || item.toolWearPerHour < 0)
                throw std::runtime_error("Invalid item definition: " + item.id);
            if (entry.contains("stats")) item.stats = entry.at("stats").get<std::unordered_map<std::string, double>>();
            if (!loaded.emplace(item.id, std::move(item)).second)
                throw std::runtime_error("Duplicate item id: " + entry.at("id").get<std::string>());
        }
        if (loaded.empty()) throw std::runtime_error("Item bank is empty");
        items_ = std::move(loaded);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

} // namespace terra::registry
