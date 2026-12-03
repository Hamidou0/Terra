#include "GameDataRegistry.h"

#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <utility>

namespace terra::registry {
using json = nlohmann::json;

namespace {
json readJson(const std::string& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Unable to open " + path);
    json result;
    input >> result;
    return result;
}

void requireUnique(std::set<std::string>& ids, const std::string& id, const std::string& kind) {
    if (id.empty()) throw std::runtime_error(kind + " has an empty id");
    if (!ids.insert(id).second) throw std::runtime_error("Duplicate " + kind + " id: " + id);
}
}

bool GameDataRegistry::load(const std::string& dataDirectory, std::string& error) {
    try {
        const auto attributesJson = readJson(dataDirectory + "/attributes.json");
        const auto racesJson = readJson(dataDirectory + "/races.json");
        const auto backgroundsJson = readJson(dataDirectory + "/backgrounds.json");
        const auto elementsJson = readJson(dataDirectory + "/elements.json");
        const auto rootJson = readJson(dataDirectory + "/spiritual_root.json");

        if (attributesJson.value("schemaVersion", 0) != 1 || racesJson.value("schemaVersion", 0) != 1 ||
            backgroundsJson.value("schemaVersion", 0) != 1 || elementsJson.value("schemaVersion", 0) != 1 ||
            rootJson.value("schemaVersion", 0) != 1)
            throw std::runtime_error("Unsupported or missing data schemaVersion (expected 1)");

        std::vector<AttributeDefinition> attributes;
        std::vector<GradeDefinition> grades;
        std::set<std::string> attributeIds;
        for (const auto& item : attributesJson.at("attributes")) {
            const std::string id = item.at("id").get<std::string>();
            requireUnique(attributeIds, id, "attribute");
            const auto range = item.at("baseRange");
            if (range.size() != 2 || range[0].get<double>() > range[1].get<double>())
                throw std::runtime_error("Invalid baseRange for attribute " + id);
            attributes.push_back({id, item.at("name").get<std::string>(), range[0].get<double>(), range[1].get<double>()});
        }

        std::set<std::string> gradeIds;
        int totalGradeWeight = 0;
        for (const auto& [id, item] : attributesJson.at("grades").items()) {
            requireUnique(gradeIds, id, "grade");
            const int weight = item.at("weight").get<int>();
            if (weight <= 0) throw std::runtime_error("Grade weight must be positive: " + id);
            totalGradeWeight += weight;
            grades.push_back({id, weight, item.at("growthMultiplier").get<double>(), item.at("maximumMultiplier").get<double>()});
        }
        if (attributes.empty() || grades.empty() || totalGradeWeight <= 0)
            throw std::runtime_error("At least one attribute and grade are required");

        std::vector<ElementDefinition> elements;
        std::set<std::string> elementIds;
        for (const auto& item : elementsJson.at("elements")) {
            const std::string id = item.at("id").get<std::string>();
            requireUnique(elementIds, id, "element");
            elements.push_back({id, item.at("name").get<std::string>(), item.at("category").get<std::string>(), item.at("color").get<std::string>()});
        }

        std::vector<RaceDefinition> races;
        std::set<std::string> raceIds;
        for (const auto& item : racesJson.at("races")) {
            RaceDefinition race;
            race.id = item.at("id").get<std::string>();
            requireUnique(raceIds, race.id, "race");
            race.name = item.at("name").get<std::string>();
            const auto lifespan = item.at("lifespanRangeYears");
            if (lifespan.size() != 2 || lifespan[0].get<int>() <= 0 || lifespan[0].get<int>() > lifespan[1].get<int>())
                throw std::runtime_error("Invalid lifespan range for race " + race.id);
            race.lifespanMinimum = lifespan[0].get<int>();
            race.lifespanMaximum = lifespan[1].get<int>();
            std::set<std::string> subraceIds;
            for (const auto& subItem : item.at("subraces")) {
                SubraceDefinition subrace;
                subrace.id = subItem.at("id").get<std::string>();
                requireUnique(subraceIds, subrace.id, "subrace");
                subrace.name = subItem.at("name").get<std::string>();
                for (const auto& [attributeId, range] : subItem.at("attributeRanges").items()) {
                    if (!attributeIds.contains(attributeId)) throw std::runtime_error("Unknown attribute in subrace range: " + attributeId);
                    if (range.size() != 2 || range[0].get<double>() > range[1].get<double>())
                        throw std::runtime_error("Invalid subrace range: " + race.id + "/" + subrace.id + "/" + attributeId);
                    subrace.attributeRanges.emplace(attributeId, std::pair{range[0].get<double>(), range[1].get<double>()});
                }
                for (const auto& [elementId, weight] : subItem.at("affinityGradeWeights").items()) {
                    if (!elementIds.contains(elementId)) throw std::runtime_error("Unknown element in subrace affinity weights: " + elementId);
                    subrace.affinityGradeWeights.emplace(elementId, weight.get<double>());
                }
                race.subraces.push_back(std::move(subrace));
            }
            if (race.subraces.empty()) throw std::runtime_error("Race has no subraces: " + race.id);
            races.push_back(std::move(race));
        }

        std::vector<BackgroundDefinition> backgrounds;
        std::set<std::string> backgroundIds;
        for (const auto& item : backgroundsJson.at("backgrounds")) {
            BackgroundDefinition background;
            background.id = item.at("id").get<std::string>();
            requireUnique(backgroundIds, background.id, "background");
            background.name = item.at("name").get<std::string>();
            background.description = item.at("description").get<std::string>();
            for (const auto& [attributeId, bonus] : item.at("attributeBonuses").items()) {
                if (!attributeIds.contains(attributeId)) throw std::runtime_error("Unknown background attribute: " + attributeId);
                background.attributeBonuses.emplace(attributeId, bonus.get<double>());
            }
            backgrounds.push_back(std::move(background));
        }
        if (races.empty() || backgrounds.empty() || elements.empty())
            throw std::runtime_error("At least one race, background, and element are required");

        SpiritualRootRules rootRules;
        const auto weights = rootJson.at("compositionWeights");
        if (weights.size() != 4) throw std::runtime_error("Spiritual root compositionWeights must have 4 entries");
        for (const auto& weight : weights) {
            const int parsed = weight.get<int>();
            if (parsed <= 0) throw std::runtime_error("Spiritual root composition weights must be positive");
            rootRules.compositionWeights.push_back(parsed);
        }
        const auto rootRange = rootJson.at("numericRange");
        if (rootRange.size() != 2 || rootRange[0].get<double>() > rootRange[1].get<double>())
            throw std::runtime_error("Invalid spiritual root numericRange");
        rootRules.minimumValue = rootRange[0].get<double>();
        rootRules.maximumValue = rootRange[1].get<double>();

        attributes_ = std::move(attributes);
        grades_ = std::move(grades);
        races_ = std::move(races);
        backgrounds_ = std::move(backgrounds);
        elements_ = std::move(elements);
        spiritualRootRules_ = std::move(rootRules);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

} // namespace terra::registry
