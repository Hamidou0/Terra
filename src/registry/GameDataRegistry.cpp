#include "GameDataRegistry.h"

#include "ItemRegistry.h"
#include "config/BalanceConfig.h"
#include "systems/TownLayoutEngine.h"
#include "systems/TownMapEngine.h"
#include "systems/IngredientPool.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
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

bool readOptionalJson(const std::string& path, json& result) {
    std::ifstream input(path);
    if (!input) return false;
    input >> result;
    return true;
}

void requireSchema(const json& root, const std::string& file) {
    if (root.value("schemaVersion", 0) != 1)
        throw std::runtime_error("Unsupported or missing schemaVersion in " + file + " (expected 1)");
}

void appendTierEntries(const std::string& dataDirectory, const std::string& partPrefix,
                       const std::string& rootKey, json& merged) {
    for (int tier = 0; tier <= 12; ++tier) {
        const std::string fileName = partPrefix + std::to_string(tier) + ".json";
        json part;
        if (!readOptionalJson(dataDirectory + "/" + fileName, part)) continue;
        requireSchema(part, fileName);
        if (!part.contains(rootKey) || !part.at(rootKey).is_array())
            throw std::runtime_error("Missing array '" + rootKey + "' in " + fileName);
        for (const auto& entry : part.at(rootKey)) merged[rootKey].push_back(entry);
    }
}

json mergeTierCatalog(const std::string& dataDirectory, const std::string& baseFile,
                      const std::string& partPrefix, const std::string& rootKey,
                      const std::string& extraPrefix = "") {
    json merged = readJson(dataDirectory + "/" + baseFile);
    requireSchema(merged, baseFile);
    if (!merged.contains(rootKey) || !merged.at(rootKey).is_array())
        throw std::runtime_error("Missing array '" + rootKey + "' in " + baseFile);
    appendTierEntries(dataDirectory, partPrefix, rootKey, merged);
    if (!extraPrefix.empty())
        appendTierEntries(dataDirectory, extraPrefix, rootKey, merged);
    return merged;
}

void requireUnique(std::set<std::string>& ids, const std::string& id, const std::string& kind) {
    if (id.empty()) throw std::runtime_error(kind + " has an empty id");
    if (!ids.insert(id).second) throw std::runtime_error("Duplicate " + kind + " id: " + id);
}

std::vector<std::string> stringArray(const json& node, const char* key) {
    std::vector<std::string> values;
    if (!node.contains(key)) return values;
    for (const auto& entry : node.at(key)) values.push_back(entry.get<std::string>());
    return values;
}

double optionalDouble(const json& node, const char* key, double fallback) {
    if (!node.contains(key)) return fallback;
    return node.at(key).get<double>();
}

int optionalInt(const json& node, const char* key, int fallback) {
    if (!node.contains(key)) return fallback;
    return node.at(key).get<int>();
}

std::string optionalString(const json& node, const char* key, const std::string& fallback = {}) {
    if (!node.contains(key)) return fallback;
    return node.at(key).get<std::string>();
}

void requireKnown(const std::set<std::string>& known, const std::string& id, const std::string& kind) {
    if (!id.empty() && !known.contains(id))
        throw std::runtime_error("Unknown " + kind + " reference: " + id);
}

bool isPowerBandName(const std::string& band) {
    return band.empty() || band == "bad" || band == "common" || band == "rare" ||
        band == "legendary";
}

int bandNameRank(const std::string& band) {
    if (band == "bad") return 0;
    if (band == "common") return 1;
    if (band == "rare") return 2;
    if (band == "legendary") return 3;
    return -1;
}
}

bool GameDataRegistry::load(const std::string& dataDirectory, std::string& error) {
    try {
        const auto attributesJson = readJson(dataDirectory + "/attributes.json");
        const auto elementsJson = readJson(dataDirectory + "/elements.json");
        const auto anatomyJson = readJson(dataDirectory + "/anatomy.json");
        const auto racesJson = readJson(dataDirectory + "/races.json");
        const auto backgroundsJson = readJson(dataDirectory + "/backgrounds.json");
        const auto rootJson = readJson(dataDirectory + "/spiritual_root.json");
        const auto realmsJson = readJson(dataDirectory + "/realms.json");
        const auto methodsJson = mergeTierCatalog(dataDirectory, "methods.json", "methods_tier_", "methods", "methods_blood_tier_");
        const auto combatStylesJson = readJson(dataDirectory + "/combat_styles.json");
        const auto techniquesJson =
            mergeTierCatalog(dataDirectory, "techniques.json", "techniques_tier_", "techniques", "techniques_blood_tier_");
        json weaponProfilesJson;
        const bool hasWeaponProfiles =
            readOptionalJson(dataDirectory + "/weapon_profiles.json", weaponProfilesJson);
        const auto utilityJson = readJson(dataDirectory + "/utility_skills.json");
        json toxinTypesJson;
        const bool hasToxinTypes = readOptionalJson(dataDirectory + "/toxin_types.json", toxinTypesJson);
        const auto organizationsJson = readJson(dataDirectory + "/organizations.json");
        const auto activitiesJson = readJson(dataDirectory + "/activities.json");
        const auto farmCropsJson = readJson(dataDirectory + "/farm_crops.json");
        const auto recipesJson = readJson(dataDirectory + "/recipes.json");
        const auto buildingsJson = readJson(dataDirectory + "/buildings.json");
        const auto templatesJson = readJson(dataDirectory + "/world_templates.json");
        const auto townTiersJson = readJson(dataDirectory + "/town_tiers.json");
        const auto townsJson = readJson(dataDirectory + "/towns.json");
        const auto locationsJson = readJson(dataDirectory + "/locations.json");
        const auto biomesJson = readJson(dataDirectory + "/biomes.json");
        const auto hazardsJson = readJson(dataDirectory + "/terrain_hazards.json");
        const auto questsJson = readJson(dataDirectory + "/quests.json");
        const auto propertiesJson = readJson(dataDirectory + "/properties.json");
        const auto enemiesJson = readJson(dataDirectory + "/enemies.json");
        const auto lootTablesJson = readJson(dataDirectory + "/loot_tables.json");
        const auto hiddenSitesJson = readJson(dataDirectory + "/hidden_sites.json");
        const auto animalsJson = readJson(dataDirectory + "/animals.json");
        const auto cookingJson = readJson(dataDirectory + "/cooking.json");
        const auto townMapsJson = readJson(dataDirectory + "/town_maps.json");
        const auto populaceJson = readJson(dataDirectory + "/populace.json");
        const auto townInteriorsJson = readJson(dataDirectory + "/town_interiors.json");

        requireSchema(attributesJson, "attributes.json");
        requireSchema(elementsJson, "elements.json");
        requireSchema(anatomyJson, "anatomy.json");
        requireSchema(racesJson, "races.json");
        requireSchema(backgroundsJson, "backgrounds.json");
        requireSchema(rootJson, "spiritual_root.json");
        requireSchema(realmsJson, "realms.json");
        requireSchema(methodsJson, "methods.json");
        requireSchema(combatStylesJson, "combat_styles.json");
        requireSchema(techniquesJson, "techniques.json");
        if (hasWeaponProfiles) requireSchema(weaponProfilesJson, "weapon_profiles.json");
        requireSchema(utilityJson, "utility_skills.json");
        if (hasToxinTypes) requireSchema(toxinTypesJson, "toxin_types.json");
        requireSchema(organizationsJson, "organizations.json");
        requireSchema(activitiesJson, "activities.json");
        requireSchema(farmCropsJson, "farm_crops.json");
        requireSchema(recipesJson, "recipes.json");
        requireSchema(buildingsJson, "buildings.json");
        requireSchema(templatesJson, "world_templates.json");
        requireSchema(townTiersJson, "town_tiers.json");
        requireSchema(townsJson, "towns.json");
        requireSchema(locationsJson, "locations.json");
        requireSchema(biomesJson, "biomes.json");
        requireSchema(hazardsJson, "terrain_hazards.json");
        requireSchema(questsJson, "quests.json");
        requireSchema(propertiesJson, "properties.json");
        requireSchema(enemiesJson, "enemies.json");
        requireSchema(lootTablesJson, "loot_tables.json");
        requireSchema(hiddenSitesJson, "hidden_sites.json");
        requireSchema(animalsJson, "animals.json");
        requireSchema(cookingJson, "cooking.json");
        requireSchema(townMapsJson, "town_maps.json");
        requireSchema(populaceJson, "populace.json");
        requireSchema(townInteriorsJson, "town_interiors.json");

        {
            PopulaceDefinition populace;
            const auto& pools = populaceJson.at("namePools");
            populace.givenNames = stringArray(pools, "givenNames");
            populace.surnames = stringArray(pools, "surnames");
            populace.epithets = stringArray(pools, "epithets");
            for (const auto& item : populaceJson.at("roles")) {
                PopulaceRoleDefinition role;
                role.id = item.at("id").get<std::string>();
                role.occupation = item.value("occupation", std::string{});
                role.workplaceServices = stringArray(item, "workplaceServices");
                role.workStartHour = item.value("workStartHour", role.workStartHour);
                role.workEndHour = item.value("workEndHour", role.workEndHour);
                role.leisureHint = item.value("leisureHint", role.leisureHint);
                role.wealthMin = item.value("wealthMin", 0);
                role.wealthMax = item.value("wealthMax", 0);
                role.lootTableId = item.value("lootTableId", std::string{});
                role.organizationPolicy =
                    item.value("organizationPolicy", std::string{});
                role.realmTier = item.value("realmTier", 0);
                role.itemBudgetId = item.value("itemBudgetId", std::string{});
                role.uniformProfileId = item.value("uniformProfileId", std::string{});
                if (item.contains("combatStyleLevels"))
                    for (const auto& [styleId, level] :
                         item.at("combatStyleLevels").items())
                        role.combatStyleLevels[styleId] = level.get<int>();
                role.combatAiTier = item.value("combatAiTier", role.combatAiTier);
                role.dialogueLines = stringArray(item, "dialogueLines");
                populace.roles.push_back(std::move(role));
            }
            if (populaceJson.contains("tierDefaults"))
                for (const auto& [tierId, counts] :
                     populaceJson.at("tierDefaults").items())
                    for (const auto& [roleId, count] : counts.items())
                        populace.tierDefaults[tierId][roleId] = count.get<int>();
            if (populaceJson.contains("townOverrides"))
                for (const auto& [townId, overrideJson] :
                     populaceJson.at("townOverrides").items()) {
                    PopulaceTownOverride override;
                    if (overrideJson.contains("counts"))
                        for (const auto& [roleId, count] :
                             overrideJson.at("counts").items())
                            override.counts[roleId] = count.get<int>();
                    if (overrideJson.contains("organizations"))
                        for (const auto& [roleId, orgId] :
                             overrideJson.at("organizations").items())
                            override.organizations[roleId] =
                                orgId.get<std::string>();
                    populace.townOverrides[townId] = std::move(override);
                }
            populace_ = std::move(populace);
        }

        averageHumanNumericValue_ = attributesJson.value("averageHumanNumericValue", 5.0);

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
        const auto& gradeTable = attributesJson.at("grades");
        std::vector<std::string> gradeOrder;
        if (attributesJson.contains("gradeOrder")) {
            for (const auto& entry : attributesJson.at("gradeOrder"))
                gradeOrder.push_back(entry.get<std::string>());
        } else {
            for (const auto& [id, item] : gradeTable.items()) {
                (void)item;
                gradeOrder.push_back(id);
            }
            std::sort(gradeOrder.begin(), gradeOrder.end());
        }
        for (const auto& id : gradeOrder) {
            if (!gradeTable.contains(id))
                throw std::runtime_error("gradeOrder references unknown grade: " + id);
            requireUnique(gradeIds, id, "grade");
            const auto& item = gradeTable.at(id);
            const int weight = item.at("weight").get<int>();
            if (weight <= 0) throw std::runtime_error("Grade weight must be positive: " + id);
            totalGradeWeight += weight;
            grades.push_back({id, weight, item.at("growthMultiplier").get<double>(),
                              item.at("maximumMultiplier").get<double>()});
        }
        if (gradeIds.size() != gradeTable.size())
            throw std::runtime_error("gradeOrder does not list every configured grade");
        if (attributes.empty() || grades.empty() || totalGradeWeight <= 0)
            throw std::runtime_error("At least one attribute and grade are required");

        std::vector<ElementDefinition> elements;
        std::set<std::string> elementIds;
        for (const auto& item : elementsJson.at("elements")) {
            ElementDefinition element;
            element.id = item.at("id").get<std::string>();
            requireUnique(elementIds, element.id, "element");
            element.name = item.at("name").get<std::string>();
            element.category = item.at("category").get<std::string>();
            element.color = item.at("color").get<std::string>();
            element.counters = stringArray(item, "counters");
            element.synergies = stringArray(item, "synergies");
            element.profoundMysteries = stringArray(item, "profoundMysteries");
            elements.push_back(std::move(element));
        }

        std::vector<CombatStyleDefinition> combatStyles;
        std::set<std::string> combatStyleIds;
        for (const auto& item : combatStylesJson.at("styles")) {
            CombatStyleDefinition style;
            style.id = item.at("id").get<std::string>();
            requireUnique(combatStyleIds, style.id, "combat style");
            style.name = item.at("name").get<std::string>();
            style.category = item.at("category").get<std::string>();
            if (style.category != "weapon" && style.category != "unarmed" &&
                style.category != "elemental" && style.category != "blood")
                throw std::runtime_error("Combat style category must be weapon, unarmed, elemental, or blood: " + style.id);
            style.description = item.value("description", std::string{});
            style.elementId = optionalString(item, "elementId");
            if (style.category == "elemental") {
                requireKnown(elementIds, style.elementId, "combat style element");
                if (style.elementId.empty())
                    throw std::runtime_error("Elemental combat style needs an element: " + style.id);
            }
            if (item.contains("trainingXpPerHour")) {
                if (!item.at("trainingXpPerHour").is_object())
                    throw std::runtime_error("Combat style trainingXpPerHour must be an object: " + style.id);
                for (const auto& [attributeId, rate] : item.at("trainingXpPerHour").items()) {
                    requireKnown(attributeIds, attributeId, "combat style training attribute");
                    if (rate.get<double>() < 0.0)
                        throw std::runtime_error("Combat style training rate must be non-negative: " +
                            style.id + " / " + attributeId);
                    style.trainingXpPerHour.emplace(attributeId, rate.get<double>());
                }
            }
            style.affinityXpPerHour = optionalDouble(item, "affinityXpPerHour", 0.0);
            if (item.contains("bonusPerLevel")) {
                const auto& bonus = item.at("bonusPerLevel");
                style.bonusPerLevel.damage = bonus.value("damage", 0.0);
                style.bonusPerLevel.speed = bonus.value("speed", 0.0);
                style.bonusPerLevel.physicalDefense = bonus.value("physicalDefense", 0.0);
                style.bonusPerLevel.soulDefense = bonus.value("soulDefense", 0.0);
                style.bonusPerLevel.staminaCostReduction = bonus.value("staminaCostReduction", 0.0);
                style.bonusPerLevel.qiCostReduction = bonus.value("qiCostReduction", 0.0);
            }
            for (const auto& levelJson : item.at("levels")) {
                CombatStyleLevelDefinition level;
                level.level = levelJson.at("level").get<int>();
                level.name = levelJson.at("name").get<std::string>();
                level.experienceRequired = levelJson.value("experienceRequired", 0.0);
                if (level.level < 0 || level.experienceRequired < 0.0)
                    throw std::runtime_error("Invalid combat style level: " + style.id);
                if (!style.levels.empty() &&
                    level.experienceRequired < style.levels.back().experienceRequired)
                    throw std::runtime_error("Combat style XP thresholds must not decrease: " + style.id);
                style.levels.push_back(std::move(level));
            }
            if (style.levels.empty())
                throw std::runtime_error("Combat style has no levels: " + style.id);
            if (item.contains("unlocks")) {
                for (const auto& unlockJson : item.at("unlocks")) {
                    CombatStyleUnlockDefinition unlock;
                    unlock.level = unlockJson.at("level").get<int>();
                    unlock.techniqueId = unlockJson.at("techniqueId").get<std::string>();
                    unlock.learnCost = unlockJson.value("learnCost", 0);
                    if (unlock.level < 0 || unlock.learnCost < 0)
                        throw std::runtime_error("Invalid combat style unlock: " + style.id);
                    style.unlocks.push_back(std::move(unlock));
                }
            }
            combatStyles.push_back(std::move(style));
        }
        if (combatStyles.empty())
            throw std::runtime_error("Combat style registry is empty");

        std::vector<WeaponProfileDefinition> weaponProfiles;
        if (hasWeaponProfiles) {
            if (!weaponProfilesJson.contains("profiles") ||
                !weaponProfilesJson.at("profiles").is_array())
                throw std::runtime_error("weapon_profiles.json must contain a profiles array");
            std::set<std::string> profileIds;
            for (const auto& item : weaponProfilesJson.at("profiles")) {
                WeaponProfileDefinition profile;
                profile.id = item.at("id").get<std::string>();
                requireUnique(profileIds, profile.id, "weapon profile");
                profile.combatStyleId = item.at("combatStyleId").get<std::string>();
                requireKnown(combatStyleIds, profile.combatStyleId, "weapon profile combat style");
                profile.damageFactor = item.value("damageFactor", 1.0);
                profile.speedFactor = item.value("speedFactor", 1.0);
                profile.bleedChance = item.value("bleedChance", 0.0);
                profile.bleedAmount = item.value("bleedAmount", 0.0);
                profile.toxinType = item.value("toxinType", std::string{});
                profile.toxinChance = item.value("toxinChance", 0.0);
                profile.toxinAmount = item.value("toxinAmount", 0.0);
                profile.bloodSpellPower = item.value("bloodSpellPower", 0.0);
                if (profile.bleedChance < 0.0 || profile.bleedChance > 1.0 ||
                    profile.bleedAmount < 0.0 || profile.toxinChance < 0.0 ||
                    profile.toxinChance > 1.0 || profile.toxinAmount < 0.0 ||
                    profile.bloodSpellPower < 0.0)
                    throw std::runtime_error("Invalid weapon profile blood fields: " + profile.id);
                if (!std::isfinite(profile.damageFactor) || profile.damageFactor <= 0.0 ||
                    !std::isfinite(profile.speedFactor) || profile.speedFactor <= 0.0)
                    throw std::runtime_error("Weapon profile factors must be positive: " + profile.id);
                weaponProfiles.push_back(std::move(profile));
            }
        }

        std::vector<AnatomyNodeDefinition> anatomyNodes;
        std::set<std::string> anatomyNodeIds;
        for (const auto& item : anatomyJson.at("nodes")) {
            AnatomyNodeDefinition node;
            node.id = item.at("id").get<std::string>();
            requireUnique(anatomyNodeIds, node.id, "anatomy node");
            node.name = item.at("name").get<std::string>();
            node.category = item.at("category").get<std::string>();
            node.weight = item.value("weight", 1.0);
            node.soulNode = item.value("soul", false);
            node.critical = item.value("critical", false);
            node.internal = item.value("internal", node.category == "vital" ||
                node.category == "cultivation" || node.category == "soul" ||
                node.category == "sense");
            node.baseHealth = item.value("baseHealth", 50.0);
            node.healthGrowthRate = item.value("healthGrowthRate", 0.004);
            node.secondary = item.value("secondary", false);
            node.dismemberable = item.value("dismemberable", node.category == "limb");
            node.healthPool = item.value("healthPool", node.id != "meridians");
            node.targetable = item.value("targetable", node.id != "meridians");
            node.meridianChannel = item.value("meridian", node.id == "meridians");
            node.bloodNode = item.value("bloodNode", node.id == "blood");
            if (item.contains("vitality")) {
                node.vitality = item.at("vitality").get<double>();
                node.vitalityDefined = true;
            }
            if (node.vitalityDefined && node.vitality < 0.0)
                throw std::runtime_error("Invalid anatomy vitality: " + node.id);
            node.baseMeridianQuality = item.value("baseQuality", 1.0);
            if (node.baseMeridianQuality <= 0.0)
                throw std::runtime_error("Invalid anatomy baseQuality: " + node.id);
            node.defenseAllocation = item.value("defenseAllocation", -1.0);
            if (item.contains("protectedBy")) {
                node.protectedBy = item.at("protectedBy").get<std::string>();
            } else {
                if (node.id == "eyes" || node.id == "ears") node.protectedBy = "head";
                else if (node.id == "heart" || node.id == "lungs" ||
                         node.id == "lower_dantian" || node.id == "central_dantian")
                    node.protectedBy = "torso";
            }
            if (node.protectedBy.empty() && item.value("protectedByTorso", false))
                node.protectedBy = "torso";
            node.protectedByTorso = node.protectedBy == "torso";
            if (node.baseHealth <= 0.0 || node.healthGrowthRate < 0.0)
                throw std::runtime_error("Invalid anatomy health values: " + node.id);
            node.targetingFactor = item.value("targetingFactor", 1.0);
            node.targetingDamageMultiplier = item.value("targetingDamageMultiplier", 1.0);
            node.targetingHitChance = item.value("targetingHitChance", 1.0);
            node.targetingSpeedMultiplier = item.value("targetingSpeedMultiplier", 1.0);
            node.specialEvadeBonus = item.value("specialEvadeBonus", 0.0);
            node.specialParryBonus = item.value("specialParryBonus", 0.0);
            node.specialSoulDefenseBonus = item.value("specialSoulDefenseBonus", 0.0);
            if (node.targetingFactor < 0.0 || node.targetingDamageMultiplier < 0.0 ||
                node.targetingHitChance < 0.0 || node.targetingHitChance > 1.0 ||
                node.targetingSpeedMultiplier < 0.0)
                throw std::runtime_error("Invalid anatomy targeting values: " + node.id);
            if (node.soulNode && node.critical)
                throw std::runtime_error("Soul anatomy node cannot be a physical critical organ: " + node.id);
            if (node.weight < 0.0 || (node.weight <= 0.0 && !node.bloodNode)) throw std::runtime_error("Anatomy node weight must be positive: " + node.id);
            if (item.contains("effects")) {
                for (const auto& [stat, value] : item.at("effects").items())
                    node.effects.emplace(stat, value.get<double>());
            }
            anatomyNodes.push_back(std::move(node));
        }
        if (anatomyNodes.empty()) throw std::runtime_error("Anatomy registry is empty");

        std::vector<RaceDefinition> races;
        std::set<std::string> raceIds;
        std::set<std::string> subraceIds;
        for (const auto& item : racesJson.at("races")) {
            RaceDefinition race;
            race.id = item.at("id").get<std::string>();
            requireUnique(raceIds, race.id, "race");
            race.name = item.at("name").get<std::string>();
            const auto lifespan = item.at("lifespanRangeYears");
            if (lifespan.size() != 2 || lifespan[0].get<int>() <= 0 ||
                lifespan[0].get<int>() > lifespan[1].get<int>())
                throw std::runtime_error("Invalid lifespan range for race " + race.id);
            race.lifespanMinimum = lifespan[0].get<int>();
            race.lifespanMaximum = lifespan[1].get<int>();
            race.baselineAnatomyNodeIds = stringArray(item, "baselineAnatomyNodeIds");
            race.incompatibleRaceIds = stringArray(item, "incompatibleRaceIds");
            const auto readDefenseAllocations = [&anatomyNodeIds](const nlohmann::json& owner,
                                                                    const std::string& label,
                                                                    std::unordered_map<std::string, double>& out) {
                if (!owner.contains("defenseAllocations")) return;
                if (!owner.at("defenseAllocations").is_object())
                    throw std::runtime_error("defenseAllocations must be an object: " + label);
                for (const auto& [nodeId, value] : owner.at("defenseAllocations").items()) {
                    requireKnown(anatomyNodeIds, nodeId, "defense allocation anatomy node");
                    const double allocation = value.get<double>();
                    if (!std::isfinite(allocation) || allocation < 0.0)
                        throw std::runtime_error("Invalid defense allocation for " + label + "/" + nodeId);
                    out[nodeId] = allocation;
                }
            };
            readDefenseAllocations(item, race.id, race.defenseAllocations);
            for (const auto& subItem : item.at("subraces")) {
                SubraceDefinition subrace;
                subrace.id = subItem.at("id").get<std::string>();
                requireUnique(subraceIds, subrace.id, "subrace");
                subrace.name = subItem.at("name").get<std::string>();
                for (const auto& [attributeId, range] : subItem.at("attributeRanges").items()) {
                    requireKnown(attributeIds, attributeId, "attribute");
                    if (range.size() != 2 || range[0].get<double>() > range[1].get<double>())
                        throw std::runtime_error("Invalid subrace range: " + race.id + "/" + subrace.id + "/" + attributeId);
                    subrace.attributeRanges.emplace(attributeId, std::pair{range[0].get<double>(), range[1].get<double>()});
                }
                if (subItem.contains("attributeGradeWeights")) {
                    for (const auto& [attributeId, weight] : subItem.at("attributeGradeWeights").items()) {
                        requireKnown(attributeIds, attributeId, "attribute");
                        if (weight.get<double>() <= 0.0)
                            throw std::runtime_error("Attribute grade weight must be positive: " + attributeId);
                        subrace.attributeGradeWeights.emplace(attributeId, weight.get<double>());
                    }
                }
                for (const auto& [elementId, weight] : subItem.at("affinityGradeWeights").items()) {
                    requireKnown(elementIds, elementId, "element");
                    if (weight.get<double>() <= 0.0)
                        throw std::runtime_error("Affinity grade weight must be positive: " + elementId);
                    subrace.affinityGradeWeights.emplace(elementId, weight.get<double>());
                }
                subrace.extraAnatomyNodeIds = stringArray(subItem, "extraAnatomyNodeIds");
                readDefenseAllocations(subItem, race.id + "/" + subrace.id,
                    subrace.defenseAllocations);
                subrace.senses = stringArray(subItem, "senses");
                subrace.movement = optionalDouble(subItem, "movement", 1.0);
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
            background.upbringing = optionalString(item, "upbringing");
            background.connections = stringArray(item, "connections");
            background.startingItemIds = stringArray(item, "startingItemIds");
            background.startingKitIds = stringArray(item, "startingKitIds");
            background.startingMethodId = optionalString(item, "startingMethodId");
            background.startingOrganizationId = optionalString(item, "startingOrganizationId");
            background.startingRankId = optionalString(item, "startingRankId");
            for (const auto& [attributeId, bonus] : item.at("attributeBonuses").items()) {
                requireKnown(attributeIds, attributeId, "attribute");
                background.attributeBonuses.emplace(attributeId, bonus.get<double>());
            }
            backgrounds.push_back(std::move(background));
        }
        if (races.empty() || backgrounds.empty() || elements.empty())
            throw std::runtime_error("At least one race, background, and element are required");

        SpiritualRootRules rootRules;
        const auto weights = rootJson.at("compositionWeights");
        if (weights.size() != 4)
            throw std::runtime_error("Spiritual root compositionWeights must have 4 entries");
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

        std::vector<RealmDefinition> realms;
        const auto& realmDefaults = realmsJson.at("defaults");
        std::set<std::string> realmIds;
        for (const auto& item : realmsJson.at("realms")) {
            RealmDefinition realm;
            realm.id = item.at("id").get<std::string>();
            requireUnique(realmIds, realm.id, "realm");
            realm.name = item.at("name").get<std::string>();
            realm.realmGroup = item.at("group").get<std::string>();
            realm.description = item.at("description").get<std::string>();
            realm.majorBreakthroughCostMultiplier = item.value("majorBreakthroughCostMultiplier",
                realmDefaults.value("majorBreakthroughCostMultiplier", 10.0));
            if (realm.majorBreakthroughCostMultiplier <= 0.0)
                throw std::runtime_error("Invalid major breakthrough cost multiplier: " + realm.id);
            realm.qiGrowthMultiplier = item.value("qiGrowthMultiplier",
                realmDefaults.value("qiGrowthMultiplier", 1.0));
            realm.coreAttributeMultiplier = item.value("coreAttributeMultiplier",
                realmDefaults.value("coreAttributeMultiplier", 1.0));
            if (realm.qiGrowthMultiplier < 0.0 || realm.coreAttributeMultiplier < 0.0)
                throw std::runtime_error("Invalid realm progression multipliers: " + realm.id);
            if (item.contains("lawRequirements")) {
                if (!item.at("lawRequirements").is_object())
                    throw std::runtime_error("Realm lawRequirements must be an object: " + realm.id);
                for (const auto& [lawId, required] : item.at("lawRequirements").items()) {
                    const double value = required.get<double>();
                    if (value < 0.0 || value > 100.0)
                        throw std::runtime_error("Invalid law requirement in realm: " + realm.id);
                    realm.lawRequirements.emplace(lawId, value);
                }
            }
            const double minorBreakthroughCostMultiplier = item.value("minorBreakthroughCostMultiplier",
                realmDefaults.value("minorBreakthroughCostMultiplier", 2.0));
            if (minorBreakthroughCostMultiplier <= 0.0)
                throw std::runtime_error("Invalid minor breakthrough cost multiplier: " + realm.id);
            const double difficultyBase = item.value("breakthroughDifficultyBase",
                realmDefaults.value("breakthroughDifficultyBase", 0.0));
            const double difficultyStep = item.value("breakthroughDifficultyStep",
                realmDefaults.value("breakthroughDifficultyStep", 2.0));
            std::set<std::string> stageIds;
            std::size_t stageIndex = 0;
            const double thresholdBase = item.value("qiThresholdBase", 0.0);
            const double thresholdStep = item.value("qiThresholdStep", 0.0);
            for (const auto& stageItem : item.at("stages")) {
                RealmStageDefinition stage;
                stage.id = stageItem.at("id").get<std::string>();
                requireUnique(stageIds, stage.id, "stage in realm " + realm.id);
                stage.name = stageItem.at("name").get<std::string>();
                stage.qiThreshold = stageItem.value("qiThreshold", thresholdBase + thresholdStep * stageIndex);
                stage.breakthroughQiCost = stageItem.value("breakthroughQiCost",
                    item.value("breakthroughQiCost", realmDefaults.at("breakthroughQiCost").get<double>()));
                stage.breakthroughCostMultiplier = stageItem.value("breakthroughCostMultiplier",
                    minorBreakthroughCostMultiplier);
                stage.breakthroughDifficulty = stageItem.value("breakthroughDifficulty",
                    difficultyBase + difficultyStep * static_cast<double>(stageIndex));
                stage.baseSuccessChance = stageItem.value("baseSuccessChance",
                    item.value("baseSuccessChance", realmDefaults.at("baseSuccessChance").get<double>()));
                stage.smallAttributeGain = stageItem.value("smallAttributeGain",
                    item.value("smallAttributeGain", realmDefaults.at("smallAttributeGain").get<double>()));
                stage.majorAttributeGain = stageItem.value("majorAttributeGain",
                    item.value("majorAttributeGain", realmDefaults.at("majorAttributeGain").get<double>()));
                stage.baseAttributeShare = stageItem.value("baseAttributeShare",
                    item.value("baseAttributeShare", realmDefaults.at("baseAttributeShare").get<double>()));
                stage.requiresSpiritualRoot = stageItem.value("requiresSpiritualRoot",
                    item.value("requiresSpiritualRoot", false));
                if (stage.qiThreshold < 0.0 || stage.breakthroughQiCost < 0.0 ||
                    stage.breakthroughCostMultiplier <= 0.0 ||
                    stage.breakthroughDifficulty < 0.0 || stage.breakthroughDifficulty > 100.0 ||
                    stage.baseSuccessChance < 0.0 || stage.baseSuccessChance > 1.0 ||
                    stage.smallAttributeGain < 0.0 || stage.majorAttributeGain < stage.smallAttributeGain ||
                    stage.baseAttributeShare < 0.0 || stage.baseAttributeShare > 1.0)
                    throw std::runtime_error("Invalid breakthrough values for stage " + realm.id + "/" + stage.id);
                if (!realm.stages.empty() && stage.qiThreshold < realm.stages.back().qiThreshold)
                    throw std::runtime_error("Realm stage Qi thresholds must not decrease: " + realm.id);
                realm.stages.push_back(std::move(stage));
                ++stageIndex;
            }
            if (realm.stages.empty()) throw std::runtime_error("Realm has no stages: " + realm.id);
            realms.push_back(std::move(realm));
        }
        if (realms.empty() || realms.front().id != "mortal_body_tempering")
            throw std::runtime_error("Realm hierarchy must begin with mortal_body_tempering");

        std::vector<MethodDefinition> methods;
        std::set<std::string> methodIds;
        for (const auto& item : methodsJson.at("methods")) {
            MethodDefinition method;
            method.id = item.at("id").get<std::string>();
            requireUnique(methodIds, method.id, "method");
            method.name = item.at("name").get<std::string>();
            method.grade = item.at("grade").get<std::string>();
            method.description = item.at("description").get<std::string>();
            method.tier = optionalInt(item, "tier", 0);
            if (method.tier < 0 || method.tier > 12)
                throw std::runtime_error("Method tier must be between 0 and 12: " + method.id);
            for (const auto& [attributeId, multiplier] : item.at("attributeGrowthMultipliers").items()) {
                requireKnown(attributeIds, attributeId, "attribute");
                if (multiplier.get<double>() < 0.0)
                    throw std::runtime_error("Method multiplier must be non-negative: " + method.id + "/" + attributeId);
                method.attributeGrowthMultipliers.emplace(attributeId, multiplier.get<double>());
            }
            if (item.contains("gainMultipliers")) {
                const auto& gains = item.at("gainMultipliers");
                std::set<std::string> anatomyIds;
                for (const auto& node : anatomyNodes) anatomyIds.insert(node.id);
                const auto readGainMap = [&](const char* key,
                                             std::unordered_map<std::string, double>& out,
                                             bool anatomyKeys) {
                    if (!gains.contains(key)) return;
                    for (const auto& [gainId, multiplier] : gains.at(key).items()) {
                        if (anatomyKeys)
                            requireKnown(anatomyIds, gainId, "gain multiplier anatomy node");
                        else
                            requireKnown(attributeIds, gainId, "gain multiplier attribute");
                        const double value = multiplier.get<double>();
                        if (value <= 0.0 || !std::isfinite(value))
                            throw std::runtime_error(
                                "Method gain multiplier must be finite and positive: " +
                                method.id + "/" + gainId);
                        out.emplace(gainId, value);
                    }
                };
                readGainMap("globalAttributes",
                            method.gainMultipliers.globalAttributes, false);
                readGainMap("bodyParts", method.gainMultipliers.bodyParts, true);
                readGainMap("soulParts", method.gainMultipliers.soulParts, true);
            }
            method.qiCapacityMultiplier = optionalDouble(item, "qiCapacityMultiplier", 1.0);
            method.qiRecoveryMultiplier = optionalDouble(item, "qiRecoveryMultiplier", 1.0);
            method.lifespanMultiplier = optionalDouble(item, "lifespanMultiplier", 1.0);
            method.tags = stringArray(item, "tags");
            if (item.contains("requirements")) {
                const auto& requirements = item.at("requirements");
                if (requirements.contains("attributes")) {
                    for (const auto& [attributeId, value] : requirements.at("attributes").items())
                        method.requirements.attributes.emplace(attributeId, value.get<double>());
                }
                method.requirements.elements = stringArray(requirements, "elements");
                method.requirements.anatomyNodes = stringArray(requirements, "anatomy");
                method.requirements.raceTags = stringArray(requirements, "raceTags");
                method.requirements.minimumRootGrade =
                    requirements.value("minimumRootGrade", std::string{});
                method.requirements.minimumRootValue =
                    requirements.value("minimumRootValue", 0.0);
                method.requirements.minimumRealmId =
                    requirements.value("minimumRealmId", std::string{});
            }
            if (item.contains("effects")) {
                const auto& effects = item.at("effects");
                method.affinityTrainingMultiplier =
                    effects.value("affinity_training", 1.0);
                method.comprehensionMultiplier = effects.value("comprehension", 1.0);
                if (method.affinityTrainingMultiplier < 0.0 || method.comprehensionMultiplier < 0.0)
                    throw std::runtime_error("Invalid method effect multiplier: " + method.id);
            }
            if (item.contains("compatibility")) {
                const auto& compatibility = item.at("compatibility");
                method.preferredElements = stringArray(compatibility, "preferredElements");
                method.opposedElements = stringArray(compatibility, "opposedElements");
                method.preferredTags = stringArray(compatibility, "preferredTags");
                method.opposedTags = stringArray(compatibility, "opposedTags");
                method.complementaryMethodIds =
                    stringArray(compatibility, "complementaryMethods");
            }
            method.flawText = item.value("flawText", std::string{});
            if (item.contains("environment")) {
                const auto& environment = item.at("environment");
                if (environment.contains("terrain")) {
                    for (const auto& [biomeId, value] : environment.at("terrain").items())
                        method.biomeMultipliers[biomeId] = value.get<double>();
                }
                if (environment.contains("layers")) {
                    for (const auto& [layerId, value] : environment.at("layers").items())
                        method.layerMultipliers[layerId] = value.get<double>();
                }
                if (environment.contains("time")) {
                    for (const auto& [timeId, value] : environment.at("time").items())
                        method.timeMultipliers[timeId] = value.get<double>();
                }
                if (environment.contains("hazardPenalty")) {
                    for (const auto& [hazardId, value] :
                        environment.at("hazardPenalty").items()) {
                        const double multiplier = value.get<double>();
                        if (!std::isfinite(multiplier) || multiplier <= 0.0)
                            throw std::runtime_error(
                                "Invalid method hazard affinity: " + method.id + "/" +
                                hazardId);
                        method.hazardPenalties[hazardId] = multiplier;
                    }
                }
                if (environment.contains("hazardResistance")) {
                    for (const auto& [hazardId, value] :
                        environment.at("hazardResistance").items()) {
                        const double resistance = value.get<double>();
                        if (!std::isfinite(resistance))
                            throw std::runtime_error(
                                "Invalid method hazard resistance: " + method.id + "/" +
                                hazardId);
                        method.hazardResistances[hazardId] =
                            std::clamp(resistance, 0.0, 0.8);
                    }
                }
                method.moonlightRequired =
                    environment.value("moonlightRequired", false);
                method.qiSensitivity =
                    std::max(0.0, environment.value("qiSensitivity", 1.0));
                method.elementSensitivity =
                    std::max(0.0, environment.value("elementSensitivity", 1.0));
                if (!std::isfinite(method.qiSensitivity) ||
                    !std::isfinite(method.elementSensitivity))
                    throw std::runtime_error(
                        "Method sensitivities must be finite: " + method.id);
                method.sunlightAffinity =
                    std::clamp(environment.value("sunlightAffinity", 0.0),
                        -1.0, 1.0);
                method.yangAffinity =
                    std::clamp(environment.value("yangAffinity", 0.0), -1.0, 1.0);
                method.yinAffinity =
                    std::clamp(environment.value("yinAffinity", 0.0), -1.0, 1.0);
            }
            methods.push_back(std::move(method));
        }

        std::vector<TechniqueDefinition> techniques;
        std::set<std::string> techniqueIds;
        for (const auto& item : techniquesJson.at("techniques")) {
            TechniqueDefinition technique;
            technique.id = item.at("id").get<std::string>();
            requireUnique(techniqueIds, technique.id, "technique");
            technique.name = item.at("name").get<std::string>();
            technique.role = item.at("role").get<std::string>();
            if (technique.role != "offense" && technique.role != "defense" &&
                technique.role != "training" && technique.role != "movement" &&
                technique.role != "exploration")
                throw std::runtime_error("Technique role must be offense, defense, training, movement, or exploration: " + technique.id);
            technique.description = item.value("description", std::string{});
            technique.elementId = optionalString(item, "elementId");
            technique.combatStyleId = optionalString(item, "combatStyleId");
            technique.requiredStyleLevel = optionalInt(item, "requiredStyleLevel", 0);
            technique.qiCost = optionalDouble(item, "qiCost", 0.0);
            technique.staminaCost = optionalDouble(item, "staminaCost", 0.0);
            technique.speed = optionalDouble(item, "speed", 1.0);
            technique.physicalDamage = optionalDouble(item, "physicalDamage", 0.0);
            technique.soulDamage = optionalDouble(item, "soulDamage", 0.0);
            technique.physicalDefense = optionalDouble(item, "physicalDefense", 0.0);
            technique.soulDefense = optionalDouble(item, "soulDefense", 0.0);
            technique.physicalParry = optionalDouble(item, "physicalParry", 0.0);
            technique.soulParry = optionalDouble(item, "soulParry", 0.0);
            technique.physicalEvade = optionalDouble(item, "physicalEvade", 0.0);
            technique.soulEvade = optionalDouble(item, "soulEvade", 0.0);
            technique.defenseKind = item.value("defenseKind", std::string{});
            if (technique.defenseKind.empty() && technique.role == "defense")
                technique.defenseKind = "guard";
            if (!technique.defenseKind.empty() && technique.defenseKind != "guard" &&
                technique.defenseKind != "parry" && technique.defenseKind != "evade")
                throw std::runtime_error("Technique defenseKind must be guard, parry, or evade: " +
                                         technique.id);
            if (technique.physicalParry < 0.0 || technique.soulParry < 0.0 ||
                technique.physicalEvade < 0.0 || technique.soulEvade < 0.0)
                throw std::runtime_error("Technique reaction ratings must be non-negative: " +
                                         technique.id);
            technique.travelSpeedFactor = optionalDouble(item, "travelSpeedFactor", 1.0);
            technique.combatSpeedBonus = optionalDouble(item, "combatSpeedBonus", 0.0);
            technique.combatSpeedFactor = optionalDouble(item, "combatSpeedFactor", 1.0);
            technique.powerMetricVersion = optionalInt(item, "powerMetricVersion", 1);
            if (technique.powerMetricVersion != 1 && technique.powerMetricVersion != 2)
                throw std::runtime_error("Technique powerMetricVersion must be 1 or 2: " +
                                         technique.id);
            technique.divineSenseCost = optionalDouble(item, "divineSenseCost", 0.0);
            technique.explorationKind = optionalString(item, "explorationKind");
            technique.scanRadius = optionalDouble(item, "scanRadius", 0.0);
            technique.scanPower = optionalDouble(item, "scanPower", 0.0);
            if (item.contains("revealChannels")) {
                if (!item.at("revealChannels").is_array())
                    throw std::runtime_error("Technique revealChannels must be an array: " + technique.id);
                for (const auto& channel : item.at("revealChannels")) {
                    const std::string id = channel.get<std::string>();
                    if (id != "divine" && id != "visual" && id != "auditory" && id != "soul")
                        throw std::runtime_error("Unknown technique reveal channel: " + id);
                    technique.revealChannels.push_back(id);
                }
            }
            if (technique.explorationKind != "" && technique.explorationKind != "divine_scan")
                throw std::runtime_error("Unknown technique explorationKind: " + technique.explorationKind);
            if (technique.scanRadius < 0.0 || technique.scanPower < 0.0)
                throw std::runtime_error("Technique scan values must be non-negative: " + technique.id);
            technique.tier = optionalInt(item, "tier", 0);
            if (technique.tier < 0)
                throw std::runtime_error("Technique tier must be non-negative: " + technique.id);
            technique.powerClassOverride = item.value("powerClassOverride", std::string{});
            technique.powerBandOverride = item.value("powerBandOverride", std::string{});
            if (!technique.powerBandOverride.empty() &&
                !isPowerBandName(technique.powerBandOverride))
                throw std::runtime_error("Invalid powerBandOverride: " + technique.id);
            technique.rank = optionalInt(item, "rank", 1);
            technique.maxLevel = optionalInt(item, "maxLevel", 10);
            technique.actuationNode = item.value("actuationNode",
                technique.role == "movement" ? std::string{"left_leg"} :
                technique.role == "defense" ? std::string{"left_arm"} :
                technique.role == "training" ? std::string{"torso"} : std::string{"right_arm"});
            technique.requiresFreeHand = item.value("requiresFreeHand",
                technique.combatStyleId == "bare_fist");
            if (item.contains("attributeXpPerHour")) {
                if (!item.at("attributeXpPerHour").is_object())
                    throw std::runtime_error("Technique attributeXpPerHour must be an object: " + technique.id);
                for (const auto& [attributeId, rate] : item.at("attributeXpPerHour").items()) {
                    const double value = rate.get<double>();
                    if (value < 0.0)
                        throw std::runtime_error("Technique attribute XP rate must be non-negative: " +
                            technique.id + " / " + attributeId);
                    technique.attributeXpPerHour.emplace(attributeId, value);
                }
            }
            {
                std::set<std::string> anatomyIds;
                for (const auto& node : anatomyNodes) anatomyIds.insert(node.id);
                const auto readWeights = [&](const char* key,
                                             std::unordered_map<std::string, double>& out) {
                    if (!item.contains(key)) return;
                    if (!item.at(key).is_object())
                        throw std::runtime_error(std::string{"Technique "} + key +
                                                 " must be an object: " + technique.id);
                    for (const auto& [nodeId, weight] : item.at(key).items()) {
                        requireKnown(anatomyIds, nodeId, "technique anatomy weight");
                        const double value = weight.get<double>();
                        if (value < 0.0 || !std::isfinite(value))
                            throw std::runtime_error(
                                "Technique anatomy weight must be non-negative: " +
                                technique.id + " / " + nodeId);
                        out.emplace(nodeId, value);
                    }
                };
                readWeights("strengthWeights", technique.strengthWeights);
                readWeights("dexterityWeights", technique.dexterityWeights);
                readWeights("soulWeights", technique.soulWeights);
                readWeights("bodyXpShares", technique.bodyXpShares);
                technique.strengthShare = optionalDouble(item, "strengthShare", 0.0);
                technique.dexterityShare = optionalDouble(item, "dexterityShare", 0.0);
                technique.visualShare = optionalDouble(item, "visualShare", 0.0);
                technique.auditoryShare = optionalDouble(item, "auditoryShare", 0.0);
                technique.travelCapable = item.value("travelCapable", false);
                technique.bleedChance = optionalDouble(item, "bleedChance", 0.0);
                technique.bleedAmount = optionalDouble(item, "bleedAmount", 0.0);
                technique.toxinType = optionalString(item, "toxinType");
                technique.toxinChance = optionalDouble(item, "toxinChance", 0.0);
                technique.toxinAmount = optionalDouble(item, "toxinAmount", 0.0);
                technique.bloodCostPercent = optionalDouble(item, "bloodCostPercent", 0.0);
                technique.bloodRestorePercent = optionalDouble(item, "bloodRestorePercent", 0.0);
                technique.bloodDrainPercent = optionalDouble(item, "bloodDrainPercent", 0.0);
                if (technique.bleedChance < 0.0 || technique.bleedChance > 1.0 ||
                    technique.toxinChance < 0.0 || technique.toxinChance > 1.0 ||
                    technique.bleedAmount < 0.0 || technique.toxinAmount < 0.0 ||
                    technique.bloodCostPercent < 0.0 || technique.bloodCostPercent > 95.0 ||
                    technique.bloodRestorePercent < 0.0 || technique.bloodRestorePercent > 100.0 ||
                    technique.bloodDrainPercent < 0.0 || technique.bloodDrainPercent > 100.0)
                    throw std::runtime_error("Invalid technique blood fields: " + technique.id);
                if (technique.strengthShare < 0.0 || technique.dexterityShare < 0.0 ||
                    technique.visualShare < 0.0 || technique.auditoryShare < 0.0 ||
                    technique.strengthShare + technique.dexterityShare +
                        technique.visualShare + technique.auditoryShare > 1.001)
                    throw std::runtime_error("Technique output shares are invalid: " +
                                             technique.id);
            }
            if (item.contains("cooldown"))
                throw std::runtime_error("Techniques have no cooldown model: " + technique.id);
            if (technique.qiCost < 0.0 || technique.staminaCost < 0.0 || technique.speed <= 0.0 ||
                technique.rank < 1 || technique.maxLevel < 1 ||
                technique.travelSpeedFactor <= 0.0 || technique.travelSpeedFactor > 1.0 ||
                technique.combatSpeedBonus < 0.0 || technique.divineSenseCost < 0.0 ||
                !std::isfinite(technique.combatSpeedFactor) ||
                technique.combatSpeedFactor < 1.0 || technique.combatSpeedFactor > 5.0)
                throw std::runtime_error("Invalid technique values: " + technique.id);
            if (technique.role == "training" &&
                (technique.physicalDamage > 0.0 || technique.soulDamage > 0.0 ||
                 technique.physicalDefense > 0.0 || technique.soulDefense > 0.0))
                throw std::runtime_error("Training techniques cannot deal damage or defend: " + technique.id);
            if (technique.role == "movement" &&
                (technique.physicalDamage > 0.0 || technique.soulDamage > 0.0))
                throw std::runtime_error("Movement techniques cannot deal damage: " + technique.id);
            if (item.contains("requirements")) {
                const auto& requirements = item.at("requirements");
                if (requirements.contains("attributes")) {
                    for (const auto& [attributeId, value] : requirements.at("attributes").items())
                        technique.requirements.attributes.emplace(attributeId, value.get<double>());
                }
                technique.requirements.elements = stringArray(requirements, "elements");
                technique.requirements.anatomyNodes = stringArray(requirements, "anatomy");
            }
            technique.combatAnatomyNodes = stringArray(item, "combatAnatomy");
            if (item.contains("targetingBonuses")) {
                for (const auto& [nodeId, bonus] : item.at("targetingBonuses").items())
                    technique.targetingBonuses[nodeId] = bonus.get<double>();
            }
            if (item.contains("environment")) {
                const auto& environment = item.at("environment");
                if (environment.contains("terrain")) {
                    for (const auto& [biomeId, value] : environment.at("terrain").items())
                        technique.terrainMultipliers[biomeId] =
                            std::max(0.0, value.get<double>());
                }
                if (environment.contains("layers")) {
                    for (const auto& [layerId, value] : environment.at("layers").items())
                        technique.layerMultipliers[layerId] =
                            std::max(0.0, value.get<double>());
                }
                if (environment.contains("time")) {
                    for (const auto& [timeId, value] : environment.at("time").items())
                        technique.timeMultipliers[timeId] =
                            std::max(0.0, value.get<double>());
                }
                technique.sunlightAffinity = std::clamp(
                    environment.value("sunlightAffinity", 0.0), -1.0, 1.0);
                technique.yangAffinity = std::clamp(
                    environment.value("yangAffinity", 0.0), -1.0, 1.0);
                technique.yinAffinity = std::clamp(
                    environment.value("yinAffinity", 0.0), -1.0, 1.0);
                technique.hasEnvironmentProfile = true;
            }
            techniques.push_back(std::move(technique));
        }

        std::vector<ToxinTypeDefinition> toxinTypes;
        {
            std::set<std::string> toxinIds;
            const auto addDefault = [&toxinTypes](const char* id, const char* name,
                double rate, double clear, const char* tag) {
                ToxinTypeDefinition def; def.id = id; def.name = name;
                def.bloodDamageRate = rate; def.naturalClearPerTick = clear;
                def.treatmentTag = tag; toxinTypes.push_back(std::move(def));
            };
            if (!hasToxinTypes || !toxinTypesJson.contains("toxins")) {
                addDefault("plant", "Plant Toxin", 0.4, 0.03, "plant_antidote");
                addDefault("venom", "Venom", 0.8, 0.02, "antivenom");
                addDefault("rot", "Rot Toxin", 0.3, 0.05, "rot_purge");
                addDefault("mineral", "Mineral Toxin", 0.5, 0.015, "mineral_binder");
                addDefault("demonic", "Demonic Toxin", 1.0, 0.01, "demonic_purge");
            } else {
                for (const auto& item : toxinTypesJson.at("toxins")) {
                    ToxinTypeDefinition def;
                    def.id = item.at("id").get<std::string>();
                    requireUnique(toxinIds, def.id, "toxin type");
                    def.name = item.at("name").get<std::string>();
                    def.description = item.value("description", std::string{});
                    def.bloodDamageRate = item.value("bloodDamageRate", 0.0);
                    def.naturalClearPerTick = item.value("naturalClearPerTick", 0.0);
                    def.treatmentTag = item.value("treatmentTag", std::string{});
                    if (!std::isfinite(def.bloodDamageRate) || def.bloodDamageRate < 0.0 ||
                        !std::isfinite(def.naturalClearPerTick) || def.naturalClearPerTick < 0.0)
                        throw std::runtime_error("Invalid toxin type rates: " + def.id);
                    toxinTypes.push_back(std::move(def));
                }
            }
            if (toxinTypes.empty()) throw std::runtime_error("Toxin registry is empty");
        }
        const auto toxinKnown = [&toxinTypes](const std::string& id) {
            return std::any_of(toxinTypes.begin(), toxinTypes.end(),
                [&id](const ToxinTypeDefinition& def) { return def.id == id; });
        };
        for (const auto& profile : weaponProfiles)
            if (!profile.toxinType.empty() && !toxinKnown(profile.toxinType))
                throw std::runtime_error("Weapon profile references unknown toxin type: " + profile.id);
        for (const auto& technique : techniques)
            if (!technique.toxinType.empty() && !toxinKnown(technique.toxinType))
                throw std::runtime_error("Technique references unknown toxin type: " + technique.id);

        std::vector<UtilitySkillDefinition> utilitySkills;
        std::set<std::string> utilityIds;
        for (const auto& item : utilityJson.at("skills")) {
            UtilitySkillDefinition skill;
            skill.id = item.at("id").get<std::string>();
            requireUnique(utilityIds, skill.id, "utility skill");
            skill.name = item.at("name").get<std::string>();
            skill.description = item.at("description").get<std::string>();
            skill.attribute = optionalString(item, "attribute");
            skill.resource = optionalString(item, "resource");
            skill.baseCost = optionalDouble(item, "baseCost", 0.0);
            skill.discoverWeight = optionalDouble(item, "discoverWeight", 1.0);
            utilitySkills.push_back(std::move(skill));
        }

        std::vector<OrganizationDefinition> organizations;
        std::set<std::string> organizationIds;
        for (const auto& item : organizationsJson.at("organizations")) {
            OrganizationDefinition organization;
            organization.id = item.at("id").get<std::string>();
            requireUnique(organizationIds, organization.id, "organization");
            organization.name = item.at("name").get<std::string>();
            organization.type = item.at("type").get<std::string>();
            organization.description = item.value("description", std::string{});
            std::set<std::string> rankIds;
            for (const auto& rankItem : item.at("ranks")) {
                RankDefinition rank;
                rank.id = rankItem.at("id").get<std::string>();
                requireUnique(rankIds, rank.id, "rank in organization " + organization.id);
                rank.name = rankItem.at("name").get<std::string>();
                rank.minimumContribution = rankItem.value("minimumContribution", 0.0);
                rank.minimumService = rankItem.value("minimumService", 0.0);
                rank.minimumReputation = rankItem.value("minimumReputation", 0.0);
                rank.minimumLoyalty = rankItem.value("minimumLoyalty", 0.0);
                rank.promotionTaskIds = stringArray(rankItem, "promotionTaskIds");
                rank.dailyStipend = rankItem.value("dailyStipend", 0);
                rank.shopDiscount = rankItem.value("shopDiscount", 0.0);
                rank.trainingDiscount = rankItem.value("trainingDiscount", 0.0);
                rank.stockItemIds = stringArray(rankItem, "stockItemIds");
                rank.stockKitId = rankItem.value("stockKitId", std::string{});
                rank.stockKitIds = stringArray(rankItem, "stockKitIds");
                rank.promotionKitIds = stringArray(rankItem, "promotionKitIds");
                organization.ranks.push_back(std::move(rank));
            }
            std::set<std::string> taskIds;
            for (const auto& taskItem : item.at("tasks")) {
                OrganizationTaskDefinition task;
                task.id = taskItem.at("id").get<std::string>();
                requireUnique(taskIds, task.id, "task in organization " + organization.id);
                task.name = taskItem.at("name").get<std::string>();
                task.description = taskItem.value("description", std::string{});
                task.kind = taskItem.value("kind", std::string{"service"});
                task.hours = std::max(1, taskItem.value("hours", 1));
                task.requiredRank = taskItem.value("requiredRank", 0);
                task.cooldownDays = std::max(0, taskItem.value("cooldownDays", 1));
                task.promotionOnly = taskItem.value("promotionOnly", false);
                task.activityId = taskItem.value("activityId", std::string{});
                task.service = taskItem.value("service", 0.0);
                task.reputation = taskItem.value("reputation", 0.0);
                task.contribution = taskItem.value("contribution", 0.0);
                task.loyalty = taskItem.value("loyalty", 0.0);
                organization.tasks.push_back(std::move(task));
            }
            for (const auto& projectItem : item.value("projects", json::array())) {
                OrganizationProjectDefinition project;
                project.id = projectItem.at("id").get<std::string>();
                project.name = projectItem.at("name").get<std::string>();
                project.description = projectItem.value("description", std::string{});
                project.kind = projectItem.value("kind", std::string{"service"});
                project.durationDays = std::max(1, projectItem.value("durationDays", 14));
                project.targetProgress = std::max(1.0, projectItem.value("targetProgress", 20.0));
                project.npcContribution = projectItem.value("npcContribution", 1.0);
                project.playerContribution = projectItem.value("playerContribution", 5.0);
                project.effectMagnitude = projectItem.value("effectMagnitude", 1.0);
                project.effectKind = projectItem.value("effectKind", std::string{});
                organization.projects.push_back(std::move(project));
            }
            organization.invitationOnly = item.value("invitationOnly", false);
            organization.headquartersTownId = item.value("headquartersTownId", std::string{});
            organization.headquartersBuildingId =
                item.value("headquartersBuildingId", std::string{});
            organization.inviteNpcId = item.value("inviteNpcId", std::string{});
            organization.minimumInviteFavor =
                item.value("minimumInviteFavor", 0.0);
            organization.rivalOrganizationIds =
                stringArray(item, "rivalOrganizationIds");
            organizations.push_back(std::move(organization));
        }

        std::vector<RelationshipStateDefinition> relationshipStates;
        std::set<std::string> relationshipStateIds;
        for (const auto& item : organizationsJson.at("relationshipStates")) {
            RelationshipStateDefinition state;
            state.id = item.at("id").get<std::string>();
            requireUnique(relationshipStateIds, state.id, "relationship state");
            state.name = item.at("name").get<std::string>();
            state.description = item.value("description", std::string{});
            relationshipStates.push_back(std::move(state));
        }

        std::vector<ActivityDefinition> activities;
        std::set<std::string> activityIds;
        for (const auto& item : activitiesJson.at("activities")) {
            ActivityDefinition activity;
            activity.id = item.at("id").get<std::string>();
            requireUnique(activityIds, activity.id, "activity");
            activity.name = item.at("name").get<std::string>();
            activity.category = item.at("category").get<std::string>();
            activity.description = item.value("description", std::string{});
            activity.attributeIds = stringArray(item, "attributeIds");
            activity.baseHours = optionalDouble(item, "baseHours", 1.0);
            activity.jobType = item.value("jobType", std::string{"daily"});
            activity.shiftStartHour = item.value("shiftStartHour", 8);
            activity.shiftEndHour = item.value("shiftEndHour", 16);
            activity.jobSlots = item.value("jobSlots", 0);
            activity.salaryPerShift = optionalDouble(item, "salaryPerShift", 0.0);
            activity.governingAttribute = item.value("governingAttribute", std::string{});
            activity.jobBoard = item.value("jobBoard", false);
            activity.gathering = item.value("gathering", false);
            activity.physical = item.value("physical", activity.gathering);
            activity.jobClass = item.value("jobClass", std::string{"mortal"});
            activity.personalOnly = item.value("personalOnly", false);
            activity.employer = item.value("employer", std::string{});
            activity.minimumTownTier = item.value("minimumTownTier", 0);
            activity.goldRewardPerHour = optionalDouble(item, "goldRewardPerHour", 0.0);
            activity.completionGoldReward = item.value("completionGoldReward", 0);
            activity.completionSpiritStoneReward = item.value("completionSpiritStoneReward", 0);
            activity.toolCategory = item.value("toolCategory", std::string{});
            activity.spiritStoneRewardPerHour = optionalDouble(item, "spiritStoneRewardPerHour", 0.0);
            activity.organizationId = optionalString(item, "organizationId");
            activity.servicePerHour = optionalDouble(item, "servicePerHour", 0.0);
            activity.reputationPerHour = optionalDouble(item, "reputationPerHour", 0.0);
            activity.contributionPerHour = optionalDouble(item, "contributionPerHour", 0.0);
            activity.loyaltyPerHour = optionalDouble(item, "loyaltyPerHour", 0.0);
            if (item.contains("attributeXpPerHour")) {
                if (!item.at("attributeXpPerHour").is_object())
                    throw std::runtime_error("Activity attributeXpPerHour must be an object: " + activity.id);
                for (const auto& [attributeId, rate] : item.at("attributeXpPerHour").items()) {
                    const double value = rate.get<double>();
                    if (value < 0.0)
                        throw std::runtime_error("Activity attribute XP rate must be non-negative: " +
                            activity.id + " / " + attributeId);
                    activity.attributeXpPerHour.emplace(attributeId, value);
                }
            }
            if (item.contains("bodyXpShares")) {
                std::set<std::string> anatomyIds;
                for (const auto& node : anatomyNodes) anatomyIds.insert(node.id);
                if (!item.at("bodyXpShares").is_object())
                    throw std::runtime_error("Activity bodyXpShares must be an object: " +
                                             activity.id);
                for (const auto& [nodeId, share] : item.at("bodyXpShares").items()) {
                    requireKnown(anatomyIds, nodeId, "activity body XP share");
                    const double value = share.get<double>();
                    if (value < 0.0 || !std::isfinite(value))
                        throw std::runtime_error(
                            "Activity body XP share must be non-negative: " + activity.id +
                            " / " + nodeId);
                    activity.bodyXpShares.emplace(nodeId, value);
                }
            }
            if (!activity.governingAttribute.empty() &&
                !activity.attributeXpPerHour.contains(activity.governingAttribute))
                throw std::runtime_error("Activity governingAttribute must have an XP rate: " +
                    activity.id);
            if (activity.baseHours <= 0.0 || activity.spiritStoneRewardPerHour < 0.0 ||
                activity.servicePerHour < 0.0 || activity.reputationPerHour < 0.0 ||
                activity.contributionPerHour < 0.0 || activity.loyaltyPerHour < 0.0 ||
                activity.goldRewardPerHour < 0.0 || activity.completionGoldReward < 0 ||
                activity.completionSpiritStoneReward < 0)
                throw std::runtime_error("Invalid activity values: " + activity.id);
            if (activity.jobClass != "mortal" && activity.jobClass != "cultivator")
                throw std::runtime_error("Activity jobClass must be mortal or cultivator: " + activity.id);
            if (activity.jobType != "daily" && activity.jobType != "contract")
                throw std::runtime_error("Activity jobType must be daily or contract: " + activity.id);
            if (activity.jobSlots < 0 || activity.salaryPerShift < 0.0)
                throw std::runtime_error("Invalid job slots or salary: " + activity.id);
            if (activity.jobType == "contract" &&
                (activity.shiftStartHour < 0 || activity.shiftEndHour > 24 ||
                 activity.shiftStartHour >= activity.shiftEndHour))
                throw std::runtime_error("Contract job needs a valid shift window: " + activity.id);
            if (activity.jobClass == "mortal" &&
                (activity.spiritStoneRewardPerHour > 0.0 ||
                 activity.completionSpiritStoneReward > 0))
                throw std::runtime_error("Mortal job cannot reward spirit stones: " + activity.id);
            activities.push_back(std::move(activity));
        }

        std::vector<FarmCropDefinition> farmCrops;
        std::set<std::string> farmCropIds;
        for (const auto& item : farmCropsJson.at("crops")) {
            FarmCropDefinition crop;
            crop.id = item.at("id").get<std::string>();
            requireUnique(farmCropIds, crop.id, "farm crop");
            crop.name = item.value("name", crop.id);
            crop.seedItemId = item.at("seedItemId").get<std::string>();
            crop.baseGrowDays = optionalDouble(item, "baseGrowDays", crop.baseGrowDays);
            crop.minAmbientQi = optionalDouble(item, "minAmbientQi", crop.minAmbientQi);
            crop.baseYield = optionalDouble(item, "baseYield", crop.baseYield);
            crop.seedReturnChance = optionalDouble(item, "seedReturnChance",
                crop.seedReturnChance);
            crop.harvestFertilityCost = optionalDouble(item, "harvestFertilityCost",
                crop.harvestFertilityCost);
            if (item.contains("seasonGrowth")) {
                if (!item.at("seasonGrowth").is_array() ||
                    item.at("seasonGrowth").size() != 4)
                    throw std::runtime_error("Farm crop seasonGrowth must have 4 entries: " +
                        crop.id);
                for (int i = 0; i < 4; ++i)
                    crop.seasonGrowth[static_cast<std::size_t>(i)] =
                        item.at("seasonGrowth")[i].get<double>();
            }
            if (crop.baseGrowDays <= 0.0 || crop.baseYield < 1.0 ||
                crop.minAmbientQi < 0.0 || crop.seedReturnChance < 0.0 ||
                crop.seedReturnChance > 1.0 || crop.harvestFertilityCost < 0.0)
                throw std::runtime_error("Invalid farm crop values: " + crop.id);
            for (double season : crop.seasonGrowth)
                if (season <= 0.0)
                    throw std::runtime_error("Farm crop season growth must be positive: " +
                        crop.id);
            farmCrops.push_back(std::move(crop));
        }

        std::vector<RecipeDefinition> recipes;
        std::set<std::string> recipeIds;
        for (const auto& item : recipesJson.at("recipes")) {
            RecipeDefinition recipe;
            recipe.id = item.at("id").get<std::string>();
            requireUnique(recipeIds, recipe.id, "recipe");
            recipe.name = item.at("name").get<std::string>();
            recipe.category = item.at("category").get<std::string>();
            recipe.outputItemId = item.at("outputItemId").get<std::string>();
            recipe.outputQuantity = optionalInt(item, "outputQuantity", 1);
            recipe.difficulty = optionalDouble(item, "difficulty", 1.0);
            if (recipe.outputQuantity <= 0 || recipe.difficulty <= 0.0)
                throw std::runtime_error("Invalid recipe values: " + recipe.id);
            for (const auto& ingredient : item.at("ingredients")) {
                RecipeIngredient parsed;
                parsed.itemId = ingredient.value("itemId", std::string{});
                parsed.quantity = ingredient.value("quantity", 1);
                parsed.tags = stringArray(ingredient, "tags");
                parsed.categories = stringArray(ingredient, "categories");
                const std::string category = ingredient.value("category", std::string{});
                if (!category.empty()) parsed.categories.push_back(category);
                parsed.tierMin = ingredient.value("tierMin", -1);
                parsed.tierMax = ingredient.value("tierMax", -1);
                if (parsed.quantity <= 0)
                    throw std::runtime_error("Invalid recipe ingredient quantity: " + recipe.id);
                if (parsed.itemId.empty() && parsed.tags.empty() &&
                    parsed.categories.empty() && parsed.tierMin < 0 && parsed.tierMax < 0)
                    throw std::runtime_error(
                        "Recipe ingredient needs an itemId or pool selector: " + recipe.id);
                if (parsed.tierMax >= 0 && parsed.tierMin >= 0 &&
                    parsed.tierMin > parsed.tierMax)
                    throw std::runtime_error("Invalid recipe ingredient tier range: " + recipe.id);
                recipe.ingredients.push_back(std::move(parsed));
            }
            recipes.push_back(std::move(recipe));
        }

        std::vector<BuildingDefinition> buildings;
        std::set<std::string> buildingIds;
        for (const auto& item : buildingsJson.at("buildings")) {
            BuildingDefinition building;
            building.id = item.at("id").get<std::string>();
            requireUnique(buildingIds, building.id, "building");
            building.name = item.at("name").get<std::string>();
            building.facilityType = item.at("facilityType").get<std::string>();
            building.description = item.value("description", std::string{});
            building.serviceActivityIds = stringArray(item, "serviceActivityIds");
            buildings.push_back(std::move(building));
        }

        std::vector<WorldTemplateDefinition> worldTemplates;
        std::set<std::string> templateIds;
        for (const auto& item : templatesJson.at("templates")) {
            WorldTemplateDefinition worldTemplate;
            worldTemplate.id = item.at("id").get<std::string>();
            requireUnique(templateIds, worldTemplate.id, "world template");
            worldTemplate.name = item.at("name").get<std::string>();
            worldTemplate.description = item.value("description", std::string{});
            worldTemplate.settlementCount = optionalInt(item, "settlementCount", 1);
            worldTemplate.raceIds = stringArray(item, "raceIds");
            if (worldTemplate.settlementCount <= 0)
                throw std::runtime_error("World template settlementCount must be positive: " + worldTemplate.id);
            worldTemplates.push_back(std::move(worldTemplate));
        }

        std::vector<TownTierDefinition> townTiers;
        std::set<std::string> townTierIds;
        for (const auto& item : townTiersJson.at("tiers")) {
            TownTierDefinition tier;
            tier.id = item.at("id").get<std::string>();
            requireUnique(townTierIds, tier.id, "town tier");
            tier.name = item.at("name").get<std::string>();
            tier.description = item.value("description", std::string{});
            const auto population = item.at("populationRange");
            if (population.size() != 2 || population[0].get<int>() < 0 ||
                population[0].get<int>() > population[1].get<int>())
                throw std::runtime_error("Invalid town tier population range: " + tier.id);
            tier.populationMinimum = population[0].get<int>();
            tier.populationMaximum = population[1].get<int>();
            tier.ambientQi = optionalDouble(item, "ambientQi", 1.0);
            tier.spiritStoneAccess = optionalString(item, "spiritStoneAccess", "none");
            if (tier.spiritStoneAccess != "none" && tier.spiritStoneAccess != "scarce" &&
                tier.spiritStoneAccess != "abundant")
                throw std::runtime_error("Invalid spiritStoneAccess for tier: " + tier.id);
            tier.commonItemTierCap = optionalInt(item, "commonItemTierCap", 0);
            tier.rareItemTierCap = optionalInt(item, "rareItemTierCap", 0);
            tier.materialTierCap = optionalInt(item, "materialTierCap", 0);
            tier.allowedServiceTypes = stringArray(item, "allowedServiceTypes");
            tier.allowedStyleCategories = stringArray(item, "allowedStyleCategories");
            tier.maxStyleRank = optionalInt(item, "maxStyleRank", 0);
            tier.maxElementalStyleRank = optionalInt(item, "maxElementalStyleRank", 0);
            tier.maxPrivateCultivatorVendors = optionalInt(item, "maxPrivateCultivatorVendors", 0);
            tier.maxPersonalCultivatorJobs = optionalInt(item, "maxPersonalCultivatorJobs", 0);
            tier.maxCultivatorTrainers = optionalInt(item, "maxCultivatorTrainers", 0);
            tier.priceMultiplier = optionalDouble(item, "priceMultiplier", 1.0);
            tier.stockMultiplier = optionalDouble(item, "stockMultiplier", 1.0);
            tier.restockDays = optionalInt(item, "restockDays", 7);
            if (item.contains("exchange")) {
                const auto& exchange = item.at("exchange");
                tier.exchange.enabled = exchange.value("enabled", false);
                tier.exchange.buyPremium = exchange.value("buyPremium", 0.10);
                tier.exchange.sellDiscount = exchange.value("sellDiscount", 0.10);
                tier.exchange.spiritStoneStock = exchange.value("spiritStoneStock", 0);
                tier.exchange.goldReserve = exchange.value("goldReserve", 0);
                tier.exchange.restockDays = exchange.value("restockDays", tier.restockDays);
            }
            if (tier.priceMultiplier <= 0.0 || tier.stockMultiplier <= 0.0 ||
                tier.restockDays <= 0 || tier.commonItemTierCap < 0 ||
                tier.rareItemTierCap < tier.commonItemTierCap ||
                tier.exchange.buyPremium < 0.0 || tier.exchange.sellDiscount < 0.0 ||
                tier.exchange.goldReserve < 0 || tier.exchange.spiritStoneStock < 0)
                throw std::runtime_error("Invalid town tier values: " + tier.id);
            townTiers.push_back(std::move(tier));
        }
        if (townTiers.empty()) throw std::runtime_error("Town tier registry is empty");

        std::vector<TownDefinition> towns;
        std::set<std::string> townIds;
        for (const auto& item : townsJson.at("towns")) {
            TownDefinition town;
            town.id = item.at("id").get<std::string>();
            requireUnique(townIds, town.id, "town");
            town.name = item.at("name").get<std::string>();
            town.description = item.value("description", std::string{});
            town.tierId = item.value("tierId", std::string{});
            town.population = item.value("population", 0);
            town.wealthLevel = item.value("wealthLevel", std::string{"modest"});
            town.securityLevel = item.value("securityLevel", std::string{"militia"});
            town.ambientQi = item.value("ambientQi", 1.0);
            town.layoutBiome = item.value("layoutBiome", std::string{});
            town.hasFormation = item.value("hasFormation", false);
            town.mapGX = item.value("mapGX", -1);
            town.mapGY = item.value("mapGY", -1);
            town.jobBoardActivityIds = stringArray(item, "jobBoardActivityIds");
            if (item.contains("travelHours")) {
                for (const auto& [otherId, hours] : item.at("travelHours").items())
                    town.travelHours[otherId] = std::max(0, hours.get<int>());
            }
            std::set<std::string> townBuildingIds;
            for (const auto& buildingJson : item.at("buildings")) {
                TownBuildingDefinition building;
                building.id = buildingJson.at("id").get<std::string>();
                requireUnique(townBuildingIds, building.id, "town building");
                building.buildingId = buildingJson.at("buildingId").get<std::string>();
                building.name = buildingJson.at("name").get<std::string>();
                building.serviceType = buildingJson.at("serviceType").get<std::string>();
                building.doctorTier = buildingJson.value("doctorTier", 1);
                building.openHour = buildingJson.value("openHour", building.openHour);
                building.closeHour = buildingJson.value("closeHour", building.closeHour);
                building.exteriorKind =
                    buildingJson.value("exteriorKind", building.exteriorKind);
                building.npcId = buildingJson.value("npcId", std::string{});
                building.organizationId = buildingJson.value("organizationId", std::string{});
                building.activityIds = stringArray(buildingJson, "activityIds");
                building.fightingGroup = buildingJson.value("fightingGroup", std::string{});
                building.marketClass = buildingJson.value("marketClass", std::string{"public_mortal"});
                if (buildingJson.contains("acceptedCurrencies")) {
                    building.acceptedCurrencies.clear();
                    for (const auto& currency : buildingJson.at("acceptedCurrencies"))
                        building.acceptedCurrencies.push_back(
                            core::currencyFromId(currency.get<std::string>()));
                }
                building.mealCurrency = core::currencyFromId(
                    buildingJson.value("mealCurrency", std::string{"gold"}));
                building.lodgingCurrency = core::currencyFromId(
                    buildingJson.value("lodgingCurrency", std::string{"gold"}));
                building.shopProfileId = buildingJson.value("shopProfileId", std::string{});
                building.stockItemIds = stringArray(buildingJson, "stockItemIds");
                building.farmGridWidth = std::clamp(
                    buildingJson.value("farmGridWidth", building.farmGridWidth), 1, 16);
                building.farmGridHeight = std::clamp(
                    buildingJson.value("farmGridHeight", building.farmGridHeight), 1, 16);
                building.buyCategories = stringArray(buildingJson, "buyCategories");
                building.sellPriceModifier = std::clamp(
                    buildingJson.value("sellPriceModifier", 0.0), 0.0, 3.0);
                building.mealItemId = buildingJson.value("mealItemId", std::string{});
                building.mealPrice = buildingJson.value("mealPrice", 0.0);
                building.mealHungerReduction = buildingJson.value("mealHungerReduction", 0.0);
                building.lodgingPrice = buildingJson.value("lodgingPrice", 0.0);
                building.lodgingHours = buildingJson.value("lodgingHours", 8);
                if (building.serviceType != "general_store" && building.serviceType != "armorer" &&
                    building.serviceType != "weaponsmith" && building.serviceType != "library" &&
                    building.serviceType != "tavern" && building.serviceType != "alchemist" &&
                    building.serviceType != "training_arena" && building.serviceType != "farm" &&
                    building.serviceType != "mission_hall" &&
                    building.serviceType != "cultivation_chamber" &&
                    building.serviceType != "town_hall" && building.serviceType != "clinic" &&
                    building.serviceType != "exchange" && building.serviceType != "spirit_vendor" &&
                    building.serviceType != "market" && building.serviceType != "spirit_forge" &&
                    building.serviceType != "method_shop" &&
                    building.serviceType != "spirit_market" &&
                    building.serviceType != "residence" &&
                    building.serviceType != "organization_hall")
                    throw std::runtime_error("Unknown town service type: " + building.serviceType);
                if (building.mealPrice < 0.0 || building.mealHungerReduction < 0.0 ||
                    building.lodgingPrice < 0.0 || building.lodgingHours <= 0)
                    throw std::runtime_error("Invalid town service values: " + building.id);
                town.buildings.push_back(std::move(building));
            }
            std::set<std::string> npcIds;
            for (const auto& npcJson : item.at("npcs")) {
                TownNpcDefinition npc;
                npc.id = npcJson.at("id").get<std::string>();
                requireUnique(npcIds, npc.id, "town npc");
                npc.name = npcJson.at("name").get<std::string>();
                npc.occupation = npcJson.at("occupation").get<std::string>();
                npc.craftingDomains = stringArray(npcJson, "craftingDomains");
                npc.teachingKnowledgeLists = stringArray(npcJson, "teachingKnowledgeLists");
                npc.demonicBlood = npcJson.value("demonicBlood", false);
                if (npcJson.contains("combatStyleLevels")) {
                    if (!npcJson.at("combatStyleLevels").is_object())
                        throw std::runtime_error("NPC combatStyleLevels must be an object: " + npc.id);
                    for (const auto& [styleId, level] : npcJson.at("combatStyleLevels").items())
                        npc.combatStyleLevels.emplace(styleId, level.get<int>());
                }
                npc.fightingGroup = npcJson.value("fightingGroup", std::string{});
                npc.combatAiTier = npcJson.value("combatAiTier", std::string{"trained"});
                npc.realmTier = npcJson.value("realmTier", 0);
                npc.itemBudgetId = npcJson.value("itemBudgetId", std::string{});
                npc.uniformProfileId = npcJson.value("uniformProfileId", std::string{});
                if (npcJson.contains("combatStyleOffers")) {
                    for (const auto& offerJson : npcJson.at("combatStyleOffers")) {
                        CombatStyleTrainingOffer offer;
                        offer.styleId = offerJson.at("styleId").get<std::string>();
                        offer.maximumRank = offerJson.value("maximumRank", 0);
                        offer.trainingCurrency = core::currencyFromId(
                            offerJson.value("trainingCurrency", std::string{"gold"}));
                        offer.trainingCostPerHour = offerJson.value("trainingCostPerHour", 0);
                        offer.lessonCurrency = core::currencyFromId(
                            offerJson.value("lessonCurrency", std::string{"gold"}));
                        offer.baseLessonCost = offerJson.value("baseLessonCost", 0);
                        if (offerJson.contains("techniqueLessonCosts")) {
                            for (const auto& [techniqueId, cost] :
                                offerJson.at("techniqueLessonCosts").items())
                                offer.techniqueLessonCosts.emplace(techniqueId, cost.get<int>());
                        }
                        npc.combatStyleOffers.push_back(std::move(offer));
                    }
                }
                npc.offeredActivityIds = stringArray(npcJson, "offeredActivityIds");
                if (npcJson.contains("methodOffers")) {
                    for (const auto& offerJson : npcJson.at("methodOffers")) {
                        MethodOfferDefinition offer;
                        offer.methodId = offerJson.at("methodId").get<std::string>();
                        offer.quality = offerJson.value("quality", std::string{"Common"});
                        offer.price = std::max(0, offerJson.value("price", 0));
                        offer.currency = core::currencyFromId(
                            offerJson.value("currency", std::string{"gold"}));
                        offer.minimumFavor = std::max(0, offerJson.value("minimumFavor", 0));
                        npc.methodOffers.push_back(std::move(offer));
                    }
                }
                if (npcJson.contains("techniqueOffers")) {
                    for (const auto& offerJson : npcJson.at("techniqueOffers")) {
                        TechniqueOfferDefinition offer;
                        offer.techniqueId = offerJson.at("techniqueId").get<std::string>();
                        offer.price = std::max(0, offerJson.value("price", 0));
                        offer.currency = core::currencyFromId(
                            offerJson.value("currency", std::string{"gold"}));
                        offer.minimumFavor = std::max(0, offerJson.value("minimumFavor", 0));
                        npc.techniqueOffers.push_back(std::move(offer));
                    }
                }
                npc.buildingId = npcJson.value("buildingId", std::string{});
                npc.homeId = npcJson.value("homeId", std::string{});
                npc.workStartHour = npcJson.value("workStartHour", 8);
                npc.workEndHour = npcJson.value("workEndHour", 20);
                npc.dialogue = npcJson.value("dialogue", std::string{});
                npc.drive = npcJson.value("drive", std::string{});
                if (npc.workStartHour < 0 || npc.workStartHour > 24 ||
                    npc.workEndHour < 0 || npc.workEndHour > 24)
                    throw std::runtime_error("Invalid town NPC schedule: " + npc.id);
                town.npcs.push_back(std::move(npc));
            }
            towns.push_back(std::move(town));
        }

        std::vector<QuestDefinition> quests;
        {
            std::set<std::string> questIds;
            std::set<std::string> allNpcIds;
            for (const auto& town : towns)
                for (const auto& npc : town.npcs) allNpcIds.insert(npc.id);
            for (const auto& item : questsJson.at("quests")) {
                QuestDefinition quest;
                quest.id = item.at("id").get<std::string>();
                requireUnique(questIds, quest.id, "quest");
                quest.name = item.at("name").get<std::string>();
                quest.description = item.value("description", std::string{});
                quest.giverNpcId = item.value("giverNpcId", std::string{});
                requireKnown(allNpcIds, quest.giverNpcId, "quest giver");
                quest.requiredQuestId = item.value("requiredQuestId", std::string{});
                quest.requiredOrganizationId =
                    item.value("requiredOrganizationId", std::string{});
                quest.requiredRealmTier = item.value("requiredRealmTier", 0);
                quest.requiredFavor = item.value("requiredFavor", 0);
                quest.repeatable = item.value("repeatable", false);
                quest.expiresDays = item.value("expiresDays", 0);
                for (const auto& objectiveJson : item.at("objectives")) {
                    QuestObjectiveDefinition objective;
                    objective.type = objectiveJson.at("type").get<std::string>();
                    objective.activityId = objectiveJson.value("activityId", std::string{});
                    objective.itemId = objectiveJson.value("itemId", std::string{});
                    objective.townId = objectiveJson.value("townId", std::string{});
                    objective.count = std::max(1, objectiveJson.value("count", 1));
                    quest.objectives.push_back(std::move(objective));
                }
                if (item.contains("rewards")) {
                    const auto& rewards = item.at("rewards");
                    quest.rewards.gold = rewards.value("gold", 0);
                    quest.rewards.spiritStones = rewards.value("spiritStones", 0);
                    quest.rewards.itemId = rewards.value("itemId", std::string{});
                    quest.rewards.itemQuantity = rewards.value("itemQuantity", 0);
                    quest.rewards.kitId = rewards.value("kitId", std::string{});
                    quest.rewards.organizationId =
                        rewards.value("organizationId", std::string{});
                    quest.rewards.service = rewards.value("service", 0.0);
                    quest.rewards.reputation = rewards.value("reputation", 0.0);
                    quest.rewards.contribution = rewards.value("contribution", 0.0);
                    quest.rewards.loyalty = rewards.value("loyalty", 0.0);
                    quest.rewards.favorNpcId = rewards.value("favorNpcId", std::string{});
                    quest.rewards.favor = rewards.value("favor", 0);
                }
                quests.push_back(std::move(quest));
            }
            for (const auto& quest : quests) {
                requireKnown(questIds, quest.requiredQuestId, "quest prerequisite");
                for (const auto& objective : quest.objectives) {
                    requireKnown(activityIds, objective.activityId, "quest activity");
                    if (objective.type == "travel") {
                        const bool knownTown = std::any_of(towns.begin(), towns.end(),
                            [&objective](const TownDefinition& town) {
                                return town.id == objective.townId;
                            });
                        if (!knownTown)
                            throw std::runtime_error("Quest references unknown town: " +
                                objective.townId);
                    }
                }
            }
        }

        std::vector<PropertyDefinition> properties;
        std::vector<FacilityDefinition> facilities;
        {
            std::set<std::string> knownTownIds;
            for (const auto& town : towns) knownTownIds.insert(town.id);
            std::set<std::string> propertyIds;
            for (const auto& item : propertiesJson.at("properties")) {
                PropertyDefinition property;
                property.id = item.at("id").get<std::string>();
                requireUnique(propertyIds, property.id, "property");
                property.name = item.at("name").get<std::string>();
                property.townId = item.at("townId").get<std::string>();
                requireKnown(knownTownIds, property.townId, "property town");
                property.kind = item.value("kind", std::string{"house"});
                property.price = std::max(0, item.value("price", 0));
                property.currency = core::currencyFromId(
                    item.value("currency", std::string{"gold"}));
                property.description = item.value("description", std::string{});
                property.rentPrice = std::max(0, item.value("rentPrice", 0));
                property.rentDays = std::max(1, item.value("rentDays", 30));
                property.bedQuality = std::clamp(item.value("bedQuality", 1.0), 0.1, 3.0);
                property.storageCapacity = std::max(0, item.value("storageCapacity", 0));
                property.cauldronTier = item.value("cauldronTier", -1);
                property.forgeTier = item.value("forgeTier", -1);
                property.garden = item.value("garden", false);
                property.townLotIndex = item.value("townLotIndex", 0);
                property.landSize = item.value("landSize", std::string{});
                properties.push_back(std::move(property));
            }
            std::set<std::string> facilityIds;
            for (const auto& item : propertiesJson.at("facilities")) {
                FacilityDefinition facility;
                facility.id = item.at("id").get<std::string>();
                requireUnique(facilityIds, facility.id, "facility");
                facility.name = item.at("name").get<std::string>();
                facility.description = item.value("description", std::string{});
                facility.requiredKind = item.value("requiredKind", std::string{"any"});
                facility.buildDays = std::max(0, item.value("buildDays", 1));
                facility.price = std::max(0, item.value("price", 0));
                facility.currency = core::currencyFromId(
                    item.value("currency", std::string{"gold"}));
                facility.maxGrade = std::max(1, item.value("maxGrade", 1));
                facility.upgradePrice = std::max(0, item.value("upgradePrice", 0));
                facility.upgradeCurrency = core::currencyFromId(
                    item.value("upgradeCurrency", std::string{"gold"}));
                facility.trainingBonusPerGrade =
                    std::max(0.0, item.value("trainingBonusPerGrade", 0.0));
                facility.trainingCostPerHour =
                    std::max(0, item.value("trainingCostPerHour", 0));
                facilities.push_back(std::move(facility));
            }
        }

        std::vector<LootTableDefinition> lootTables;
        {
            std::set<std::string> tableIds;
            for (const auto& item : lootTablesJson.at("lootTables")) {
                LootTableDefinition table;
                table.id = item.at("id").get<std::string>();
                requireUnique(tableIds, table.id, "loot table");
                table.itemBudgetId = item.value("itemBudgetId", std::string{});
                table.containerProfileId = item.value("containerProfileId", std::string{});
                table.tier = item.value("tier", -1);
                for (const auto& rollJson : item.at("rolls")) {
                    LootRollDefinition roll;
                    roll.itemId = rollJson.value("itemId", std::string{});
                    roll.category = rollJson.value("category", std::string{});
                    roll.tier = rollJson.value("tier", -1);
                    roll.chance = rollJson.value("chance", 1.0);
                    roll.minQty = std::max(1, rollJson.value("minQty", rollJson.value("quantity", 1)));
                    roll.maxQty = std::max(roll.minQty, rollJson.value("maxQty", roll.minQty));
                    roll.currency = rollJson.value("currency", std::string{});
                    roll.currencyMin = std::max(0, rollJson.value("currencyMin", 0));
                    roll.currencyMax = std::max(roll.currencyMin, rollJson.value("currencyMax", roll.currencyMin));
                    if (roll.chance < 0.0 || roll.chance > 1.0)
                        throw std::runtime_error("Invalid loot roll chance in table: " + table.id);
                    if (roll.itemId.empty() && roll.category.empty() && roll.currency.empty())
                        throw std::runtime_error("Loot roll needs itemId, category, or currency: " + table.id);
                    table.rolls.push_back(std::move(roll));
                }
                lootTables.push_back(std::move(table));
            }
        }
        std::vector<EnemyProfileDefinition> enemies;
        {
            std::set<std::string> enemyIds;
            std::set<std::string> techniqueIds;
            for (const auto& technique : techniques) techniqueIds.insert(technique.id);
            std::set<std::string> tableIds;
            for (const auto& table : lootTables) tableIds.insert(table.id);
            for (const auto& item : enemiesJson.at("enemies")) {
                EnemyProfileDefinition enemy;
                enemy.id = item.at("id").get<std::string>();
                requireUnique(enemyIds, enemy.id, "enemy");
                enemy.name = item.at("name").get<std::string>();
                enemy.kind = item.value("kind", std::string{"beast"});
                enemy.tierMin = std::max(0, item.value("tierMin", 0));
                enemy.tierMax = std::max(enemy.tierMin, item.value("tierMax", enemy.tierMin));
                enemy.attributeScale = std::max(0.1, item.value("attributeScale", 1.0));
                enemy.demonicBlood = item.value("demonicBlood", false);
                enemy.techniqueIds = stringArray(item, "techniqueIds");
                for (const auto& techniqueId : enemy.techniqueIds)
                    requireKnown(techniqueIds, techniqueId, "enemy technique");
                enemy.lootTableId = item.value("lootTableId", std::string{});
                requireKnown(tableIds, enemy.lootTableId, "enemy loot table");
                enemy.itemBudgetId = item.value("itemBudgetId", std::string{});
                enemies.push_back(std::move(enemy));
            }
        }
        std::vector<HiddenSiteTemplateDefinition> hiddenSites;
        {
            std::set<std::string> siteIds;
            std::set<std::string> enemyIds;
            for (const auto& enemy : enemies) enemyIds.insert(enemy.id);
            std::set<std::string> tableIds;
            for (const auto& table : lootTables) tableIds.insert(table.id);
            for (const auto& item : hiddenSitesJson.at("hiddenSites")) {
                HiddenSiteTemplateDefinition site;
                site.id = item.at("id").get<std::string>();
                requireUnique(siteIds, site.id, "hidden site");
                site.name = item.at("name").get<std::string>();
                site.kind = item.value("kind", std::string{"cave"});
                site.parentKinds = stringArray(item, "parentKinds");
                site.minTier = std::max(0, item.value("minTier", 0));
                site.maxTier = std::max(site.minTier, item.value("maxTier", 4));
                site.depthMin = std::max(1, item.value("depthMin", 2));
                site.depthMax = std::max(site.depthMin, item.value("depthMax", site.depthMin));
                site.guardianProfileId = item.value("guardianProfileId", std::string{});
                requireKnown(enemyIds, site.guardianProfileId, "site guardian");
                site.lootTableId = item.value("lootTableId", std::string{});
                requireKnown(tableIds, site.lootTableId, "site loot table");
                site.chestTableId = item.value("chestTableId", std::string{});
                requireKnown(tableIds, site.chestTableId, "site chest table");
                site.ancientChance = std::clamp(item.value("ancientChance", 0.0), 0.0, 1.0);
                site.respawnDays = std::max(1, item.value("respawnDays", 14));
                hiddenSites.push_back(std::move(site));
            }
        }

        std::vector<AnimalDefinition> animals;
        {
            std::set<std::string> animalIds;
            std::set<std::string> enemyIds;
            for (const auto& enemy : enemies) enemyIds.insert(enemy.id);
            for (const auto& item : animalsJson.at("animals")) {
                AnimalDefinition animal;
                animal.id = item.at("id").get<std::string>();
                requireUnique(animalIds, animal.id, "animal");
                animal.name = item.at("name").get<std::string>();
                animal.kind = item.value("kind", std::string{"beast"});
                animal.habitats = stringArray(item, "habitats");
                animal.minAmbient = std::max(0.0, item.value("minAmbient", 0.0));
                animal.huntChance = std::clamp(item.value("huntChance", 0.4), 0.0, 1.0);
                animal.fleeChance = std::clamp(item.value("fleeChance", 0.0), 0.0, 1.0);
                animal.aggression = std::clamp(item.value("aggression", 0.5), 0.0, 1.0);
                animal.packMin = std::max(1, item.value("packMin", 1));
                animal.packMax = std::max(animal.packMin, item.value("packMax", animal.packMin));
                animal.profileId = item.value("profileId", std::string{});
                requireKnown(enemyIds, animal.profileId, "animal enemy profile");
                animal.tier = std::max(0, item.value("tier", 0));
                animal.sprite = item.value("sprite", std::string{});
                animal.description = item.value("description", std::string{});
                if (item.contains("tint") && item.at("tint").is_array() &&
                    item.at("tint").size() == 3) {
                    for (int i = 0; i < 3; ++i)
                        animal.tint[static_cast<std::size_t>(i)] = std::clamp(
                            item.at("tint")[static_cast<std::size_t>(i)].get<float>(),
                            0.0f, 4.0f);
                }
                animal.farmable = item.value("farmable", false);
                animal.meatItemId = item.value("meatItemId", std::string{});
                animal.produceItemId = item.value("produceItemId", std::string{});
                animal.produceDays = std::max(0, item.value("produceDays", 0));
                animal.growDays = std::max(0, item.value("growDays", 0));
                animal.capacityCost = std::max(1, item.value("capacityCost", 1));
                animal.feedItemId = item.value("feedItemId", std::string{});
                animal.price = std::max(0, item.value("price", 0));
                animal.currency = item.value("currency", std::string{"gold"});
                animal.breedDays = std::max(0, item.value("breedDays", 0));
                if (item.contains("seasonMultipliers")) {
                    const auto& seasons = item.at("seasonMultipliers");
                    animal.seasonSpring = std::clamp(seasons.value("spring", 1.0), 0.05, 4.0);
                    animal.seasonSummer = std::clamp(seasons.value("summer", 1.0), 0.05, 4.0);
                    animal.seasonAutumn = std::clamp(seasons.value("autumn", 1.0), 0.05, 4.0);
                    animal.seasonWinter = std::clamp(seasons.value("winter", 1.0), 0.05, 4.0);
                }
                animals.push_back(std::move(animal));
            }
        }

        std::vector<CookingRecipeDefinition> cookingRecipes;
        {
            std::set<std::string> recipeIds;
            for (const auto& item : cookingJson.at("recipes")) {
                CookingRecipeDefinition recipe;
                recipe.id = item.at("id").get<std::string>();
                requireUnique(recipeIds, recipe.id, "cooking recipe");
                recipe.name = item.at("name").get<std::string>();
                recipe.outputItemId = item.at("outputItemId").get<std::string>();
                recipe.outputQty = std::max(1, item.value("outputQty", 1));
                recipe.minutes = std::max(1, item.value("minutes", 20));
                recipe.station = item.value("station", std::string{"any"});
                recipe.requiredCookingLevel =
                    std::max(0, item.value("requiredCookingLevel", 0));
                recipe.buffId = item.value("buffId", std::string{});
                recipe.buffHours = std::max(0.0, item.value("buffHours", 0.0));
                recipe.cultivationMultiplier =
                    std::max(0.1, item.value("cultivationMultiplier", 1.0));
                recipe.sleepRecoveryBonus =
                    std::max(0.0, item.value("sleepRecoveryBonus", 0.0));
                recipe.hungerRateMultiplier =
                    std::clamp(item.value("hungerRateMultiplier", 1.0), 0.05, 3.0);
                for (const auto& input : item.at("inputs")) {
                    CookingIngredient ingredient;
                    ingredient.itemId = input.value("itemId", std::string{});
                    ingredient.quantity = std::max(1, input.value("quantity", 1));
                    ingredient.tags = stringArray(input, "tags");
                    ingredient.categories = stringArray(input, "categories");
                    const std::string category = input.value("category", std::string{});
                    if (!category.empty()) ingredient.categories.push_back(category);
                    ingredient.tierMin = input.value("tierMin", -1);
                    ingredient.tierMax = input.value("tierMax", -1);
                    if (ingredient.itemId.empty() && ingredient.tags.empty() &&
                        ingredient.categories.empty() && ingredient.tierMin < 0 &&
                        ingredient.tierMax < 0)
                        throw std::runtime_error(
                            "Cooking ingredient needs an itemId or pool selector: " + recipe.id);
                    if (ingredient.tierMax >= 0 && ingredient.tierMin >= 0 &&
                        ingredient.tierMin > ingredient.tierMax)
                        throw std::runtime_error("Invalid cooking ingredient tier range: " +
                            recipe.id);
                    recipe.inputs.push_back(std::move(ingredient));
                }
                if (recipe.inputs.empty())
                    throw std::runtime_error("Cooking recipe needs inputs: " + recipe.id);
                cookingRecipes.push_back(std::move(recipe));
            }
        }

        std::vector<LocationDefinition> locations;
        {
            std::set<std::string> knownTownIds;
            for (const auto& town : towns) knownTownIds.insert(town.id);
            std::set<std::string> locationIds;
            for (const auto& item : locationsJson.at("locations")) {
                LocationDefinition location;
                location.id = item.at("id").get<std::string>();
                requireUnique(locationIds, location.id, "location");
                location.name = item.at("name").get<std::string>();
                location.townId = item.at("townId").get<std::string>();
                requireKnown(knownTownIds, location.townId, "location town");
                location.kind = item.value("kind", std::string{"wilds"});
                location.ambientQi = item.value("ambientQi", 1.0);
                if (item.contains("elementalLean")) {
                    for (const auto& [elementId, weight] : item.at("elementalLean").items()) {
                        requireKnown(elementIds, elementId, "location element");
                        if (weight.get<double>() < 0.0)
                            throw std::runtime_error("Invalid location lean: " + location.id);
                        location.elementalLean[elementId] = weight.get<double>();
                    }
                }
                location.travelHours = std::max(0, item.value("travelHours", 1));
                location.travelMinutes = std::max(0, item.value("travelMinutes", 0));
                location.routeToTownId = item.value("routeToTownId", std::string{});
                location.activities = stringArray(item, "activities");
                location.buildingId = item.value("buildingId", std::string{});
                location.gatherPoolIds = stringArray(item, "gatherPoolIds");
                if (item.contains("resources")) {
                    for (const auto& resourceJson : item.at("resources")) {
                        ResourceNodeDefinition resource;
                        resource.itemId = resourceJson.at("itemId").get<std::string>();
                        resource.attribute =
                            resourceJson.value("attribute", std::string{"insight"});
                        resource.abundance =
                            std::max(0.0, resourceJson.value("abundance", 1.0));
                        resource.toolCategory =
                            resourceJson.value("toolCategory", std::string{});
                        resource.danger =
                            std::clamp(resourceJson.value("danger", 0.0), 0.0, 1.0);
                        resource.hive = resourceJson.value("hive", false);
                        location.resources.push_back(std::move(resource));
                    }
                }
                locations.push_back(std::move(location));
            }
        }

        std::vector<HazardDefinition> hazards;
        std::set<std::string> hazardIds;
        static const std::set<std::string> hazardCategories = {
            "burn", "toxin", "mixed", "environmental"};
        for (const auto& item : hazardsJson.at("hazards")) {
            HazardDefinition hazard;
            hazard.id = item.at("id").get<std::string>();
            requireUnique(hazardIds, hazard.id, "terrain hazard");
            hazard.name = item.value("name", hazard.id);
            hazard.category = item.value("category", std::string{"environmental"});
            if (!hazardCategories.contains(hazard.category))
                throw std::runtime_error("Unknown terrain hazard category: " +
                    hazard.id + "/" + hazard.category);
            if (item.contains("exposure")) {
                const auto& exposure = item.at("exposure");
                if (exposure.contains("effects")) {
                    for (const auto& effectJson : exposure.at("effects")) {
                        HazardEffectDefinition effect;
                        effect.kind = effectJson.at("kind").get<std::string>();
                        if (effect.kind != "burn" && effect.kind != "toxin")
                            throw std::runtime_error("Unknown terrain hazard effect kind: " +
                                hazard.id + "/" + effect.kind);
                        effect.target = effectJson.value("target",
                            std::string{"all_anatomy"});
                        effect.injuryType = effectJson.value("injuryType",
                            std::string{"environmental_burn"});
                        effect.toxinType = effectJson.value("toxinType", std::string{});
                        effect.basePerTick = std::max(0.0,
                            effectJson.value("basePerTick", 0.0));
                        effect.baseLoadPerTick = std::max(0.0,
                            effectJson.value("baseLoadPerTick", 0.0));
                        if (effect.kind == "toxin" &&
                            (effect.toxinType.empty() || effect.baseLoadPerTick < 0.0))
                            throw std::runtime_error("Terrain toxin effect needs a toxinType: " +
                                hazard.id);
                        hazard.effects.push_back(std::move(effect));
                    }
                }
                if (exposure.contains("qiScaling")) {
                    const auto& scaling = exposure.at("qiScaling");
                    hazard.referenceQi = scaling.value("referenceQi", hazard.referenceQi);
                    hazard.qiExponent = scaling.value("exponent", hazard.qiExponent);
                    hazard.minQiMultiplier = scaling.value("minMultiplier",
                        hazard.minQiMultiplier);
                    hazard.maxQiMultiplier = scaling.value("maxMultiplier",
                        hazard.maxQiMultiplier);
                }
                hazard.minEntryTickFraction = exposure.value("minEntryTickFraction",
                    hazard.minEntryTickFraction);
                hazard.appliesWhileStanding = exposure.value("appliesWhileStanding", true);
                hazard.appliesOnTraversal = exposure.value("appliesOnTraversal", true);
            }
            if (hazard.referenceQi <= 0.0 || hazard.minQiMultiplier < 0.0 ||
                hazard.maxQiMultiplier < hazard.minQiMultiplier ||
                hazard.minEntryTickFraction < 0.0)
                throw std::runtime_error("Invalid terrain hazard exposure tuning: " +
                    hazard.id);
            hazards.push_back(std::move(hazard));
        }

        std::vector<BiomeDefinition> biomes;
        {
            std::set<std::string> knownTownIds;
            for (const auto& town : towns) knownTownIds.insert(town.id);
            std::set<std::string> biomeIds;
            for (const auto& item : biomesJson.at("biomes")) {
                BiomeDefinition biome;
                biome.id = item.at("id").get<std::string>();
                requireUnique(biomeIds, biome.id, "biome");
                biome.name = item.at("name").get<std::string>();
                biome.family = item.value("family", std::string{"verdant"});
                biome.layer = item.value("layer", std::string{"surface"});
                biome.attunement = item.value("attunement", std::string{});
                biome.qiMinimum = std::max(0.0, item.value("qiMinimum", 0.1));
                biome.qiMaximum = std::max(biome.qiMinimum,
                    item.value("qiMaximum", biome.qiMinimum));
                if (item.contains("elements")) {
                    for (const auto& [elementId, weight] : item.at("elements").items()) {
                        requireKnown(elementIds, elementId, "biome element");
                        if (weight.get<double>() > 0.0)
                            biome.elements[elementId] = weight.get<double>();
                    }
                }
                if (item.contains("regionWeights")) {
                    for (const auto& [townId, weight] : item.at("regionWeights").items()) {
                        requireKnown(knownTownIds, townId, "biome region town");
                        if (weight.get<double>() > 0.0)
                            biome.regionWeights[townId] = weight.get<double>();
                    }
                }
                biome.resources = stringArray(item, "resources");
                biome.gatherPoolIds = stringArray(item, "gatherPoolIds");
                biome.hazards = stringArray(item, "hazards");
                for (const auto& hazardId : biome.hazards)
                    requireKnown(hazardIds, hazardId, "biome hazard");
                biome.caveBiome = item.value("caveBiome", std::string{});
                biome.peakBiome = item.value("peakBiome", std::string{});
                biome.caveAccess = item.value("caveAccess", false);
                biome.peakAccess = item.value("peakAccess", false);
                biome.walkable = item.value("walkable", true);
                biome.rare = item.value("rare", false);
                biome.river = item.value("river", false);
                biome.travelMinutes = std::max(1, item.value("travelMinutes", 20));
                biome.rarityWeight = std::max(1, item.value("rarityWeight", 1));
                // Yang/Yin lean: explicit values win, otherwise infer from the
                // elemental mix so every biome has a cosmological character.
                {
                    static const std::set<std::string> yangElements = {
                        "light", "fire", "wind", "lightning", "life",
                        "destruction"};
                    double yangWeight = 0.0;
                    double yinWeight = 0.0;
                    for (const auto& [elementId, weight] : biome.elements) {
                        if (yangElements.contains(elementId)) yangWeight += weight;
                        else yinWeight += weight;
                    }
                    if (item.contains("yang"))
                        biome.yang = std::clamp(item.value("yang", 0.5), 0.0, 1.0);
                    else
                        biome.yang = std::clamp(0.5 + 0.5 * (yangWeight - yinWeight) /
                            (yangWeight + yinWeight + 0.001), 0.0, 1.0);
                    biome.yin = item.contains("yin")
                        ? std::clamp(item.value("yin", 0.5), 0.0, 1.0)
                        : std::clamp(1.0 - biome.yang, 0.0, 1.0);
                    if (biome.layer == "cave") {
                        biome.yin = std::min(1.0, biome.yin + 0.2);
                        biome.yang *= 0.6;
                    } else if (biome.layer == "peak") {
                        biome.yang = std::min(1.0, biome.yang + 0.15);
                    }
                }
                biomes.push_back(std::move(biome));
            }
            for (auto& biome : biomes) {
                if (!biome.caveBiome.empty()) {
                    requireKnown(biomeIds, biome.caveBiome, "biome cave link");
                    const auto target = std::find_if(biomes.begin(), biomes.end(),
                        [&biome](const BiomeDefinition& entry) {
                            return entry.id == biome.caveBiome;
                        });
                    if (target == biomes.end() || target->layer != "cave")
                        throw std::runtime_error("Cave link must target a cave-layer biome: " +
                            biome.id + " -> " + biome.caveBiome);
                }
                if (!biome.peakBiome.empty())
                    requireKnown(biomeIds, biome.peakBiome, "biome peak link");
                if (biome.layer == "surface") {
                    const bool anyWeight = std::any_of(biome.regionWeights.begin(),
                        biome.regionWeights.end(),
                        [](const auto& entry) { return entry.second > 0.0; });
                    if (!anyWeight)
                        throw std::runtime_error("Surface biome has no positive region weight: " +
                            biome.id);
                    if (biome.caveAccess && biome.caveBiome.empty())
                        throw std::runtime_error("Cave access requires an explicit caveBiome: " +
                            biome.id);
                    if (biome.peakAccess && biome.peakBiome.empty())
                        throw std::runtime_error("Peak access requires an explicit peakBiome: " +
                            biome.id);
                }
                if (!biome.caveAccess) biome.caveBiome.clear();
                if (!biome.peakAccess) biome.peakBiome.clear();
            }
            // Coverage invariants (plan §5.6): every cave and peak-layer biome
            // must be reachable through at least one weighted surface parent.
            for (const auto& biome : biomes) {
                if (biome.layer != "cave" && biome.layer != "peak") continue;
                const bool linked = std::any_of(biomes.begin(), biomes.end(),
                    [&biome](const BiomeDefinition& parent) {
                        if (parent.layer != "surface") return false;
                        const bool anyWeight = std::any_of(parent.regionWeights.begin(),
                            parent.regionWeights.end(),
                            [](const auto& entry) { return entry.second > 0.0; });
                        if (!anyWeight) return false;
                        return biome.layer == "cave"
                            ? (parent.caveAccess && parent.caveBiome == biome.id)
                            : (parent.peakAccess && parent.peakBiome == biome.id);
                    });
                if (!linked)
                    throw std::runtime_error("Unlinked " + biome.layer + " biome: " +
                        biome.id + " has no weighted surface parent link");
            }
        }

        // Internal cross-reference validation.
        for (const auto& element : elements) {
            for (const auto& counter : element.counters) requireKnown(elementIds, counter, "element counter");
            for (const auto& synergy : element.synergies) requireKnown(elementIds, synergy, "element synergy");
        }
        for (const auto& race : races) {
            for (const auto& nodeId : race.baselineAnatomyNodeIds) requireKnown(anatomyNodeIds, nodeId, "anatomy node");
            for (const auto& otherRace : race.incompatibleRaceIds) requireKnown(raceIds, otherRace, "incompatible race");
            for (const auto& subrace : race.subraces) {
                for (const auto& nodeId : subrace.extraAnatomyNodeIds) requireKnown(anatomyNodeIds, nodeId, "anatomy node");
                for (const auto& [attributeId, weight] : subrace.attributeGradeWeights) {
                    (void)weight;
                    requireKnown(attributeIds, attributeId, "attribute grade weight");
                }
            }
        }
        for (const auto& background : backgrounds) {
            requireKnown(methodIds, background.startingMethodId, "starting method");
            if (!background.startingOrganizationId.empty()) {
                const auto organization = std::find_if(organizations.begin(), organizations.end(),
                    [&background](const auto& entry) { return entry.id == background.startingOrganizationId; });
                if (organization == organizations.end())
                    throw std::runtime_error("Unknown starting organization: " + background.startingOrganizationId);
                if (!background.startingRankId.empty()) {
                    const bool rankFound = std::any_of(organization->ranks.begin(), organization->ranks.end(),
                        [&background](const auto& rank) { return rank.id == background.startingRankId; });
                    if (!rankFound)
                        throw std::runtime_error("Unknown starting rank: " + background.startingRankId);
                }
            }
        }
        std::set<std::string> methodBiomeIds;
        for (const auto& biome : biomes) methodBiomeIds.insert(biome.id);
        static const std::set<std::string> validLayers = {"surface", "cave", "peak"};
        static const std::set<std::string> validTimes = {"dawn", "day", "dusk", "night"};
        for (const auto& method : methods) {
            requireKnown(gradeIds, method.grade, "method grade");
            for (const auto& [attributeId, value] : method.requirements.attributes) {
                (void)value;
                requireKnown(attributeIds, attributeId, "method requirement");
            }
            for (const auto& elementId : method.requirements.elements) requireKnown(elementIds, elementId, "method element");
            for (const auto& nodeId : method.requirements.anatomyNodes) requireKnown(anatomyNodeIds, nodeId, "method anatomy");
            for (const auto& elementId : method.preferredElements) requireKnown(elementIds, elementId, "method preferred element");
            for (const auto& elementId : method.opposedElements) requireKnown(elementIds, elementId, "method opposed element");
            for (const auto& complementaryId : method.complementaryMethodIds)
                requireKnown(methodIds, complementaryId, "method complementary");
            requireKnown(realmIds, method.requirements.minimumRealmId, "method minimum realm");

            // Unified preferred/opposed sets (plan §3.2): no element id may
            // appear on both sides; preferred wins only after validation.
            std::set<std::string> preferredSet(method.requirements.elements.begin(),
                method.requirements.elements.end());
            preferredSet.insert(method.preferredElements.begin(),
                method.preferredElements.end());
            for (const auto& tag : method.preferredTags)
                if (elementIds.contains(tag)) preferredSet.insert(tag);
            for (const auto& tag : method.tags)
                if (elementIds.contains(tag)) preferredSet.insert(tag);
            std::set<std::string> opposedSet(method.opposedElements.begin(),
                method.opposedElements.end());
            for (const auto& tag : method.opposedTags)
                if (elementIds.contains(tag)) opposedSet.insert(tag);
            for (const auto& elementId : preferredSet) {
                if (opposedSet.contains(elementId))
                    throw std::runtime_error(
                        "Method element cannot be both preferred and opposed: " +
                        method.id + "/" + elementId);
            }
            if (method.qiSensitivity < 0.0 || method.elementSensitivity < 0.0 ||
                !std::isfinite(method.qiSensitivity) ||
                !std::isfinite(method.elementSensitivity))
                throw std::runtime_error("Method sensitivities must be non-negative: " +
                    method.id);
            for (const auto& [biomeId, multiplier] : method.biomeMultipliers) {
                if (!methodBiomeIds.contains(biomeId))
                    throw std::runtime_error("Unknown method terrain biome: " +
                        method.id + "/" + biomeId);
                if (!std::isfinite(multiplier) || multiplier <= 0.0)
                    throw std::runtime_error("Invalid method terrain multiplier: " +
                        method.id + "/" + biomeId);
            }
            for (const auto& [layerId, multiplier] : method.layerMultipliers) {
                if (!validLayers.contains(layerId))
                    throw std::runtime_error("Unknown method environment layer: " +
                        method.id + "/" + layerId);
                if (!std::isfinite(multiplier) || multiplier <= 0.0)
                    throw std::runtime_error("Invalid method layer multiplier: " +
                        method.id + "/" + layerId);
            }
            for (const auto& [timeId, multiplier] : method.timeMultipliers) {
                if (!validTimes.contains(timeId))
                    throw std::runtime_error("Unknown method environment time: " +
                        method.id + "/" + timeId);
                if (!std::isfinite(multiplier) || multiplier <= 0.0)
                    throw std::runtime_error("Invalid method time multiplier: " +
                        method.id + "/" + timeId);
            }
            for (const auto& [hazardId, multiplier] : method.hazardPenalties) {
                if (!hazardIds.contains(hazardId))
                    throw std::runtime_error("Unknown method hazard affinity: " +
                        method.id + "/" + hazardId);
                if (!std::isfinite(multiplier) || multiplier <= 0.0)
                    throw std::runtime_error("Invalid method hazard affinity: " +
                        method.id + "/" + hazardId);
            }
            for (const auto& [hazardId, resistance] : method.hazardResistances) {
                if (!hazardIds.contains(hazardId))
                    throw std::runtime_error("Unknown method hazard resistance: " +
                        method.id + "/" + hazardId);
                if (!std::isfinite(resistance) || resistance < 0.0 || resistance > 0.8)
                    throw std::runtime_error("Invalid method hazard resistance: " +
                        method.id + "/" + hazardId);
            }

            // Blood methods use locked option B: fire+life preferred,
            // water+ice opposed, no element-gated requirements, cave/surface
            // favoured over peak, dawn/day over night, fire/life hazard shape.
            const bool isBlood = method.id.rfind("blood_", 0) == 0 ||
                std::find(method.tags.begin(), method.tags.end(), "blood") !=
                    method.tags.end();
            if (isBlood) {
                const std::set<std::string> fireLife = {"fire", "life"};
                const std::set<std::string> waterIce = {"water", "ice"};
                std::set<std::string> preferredElements(method.preferredElements.begin(),
                    method.preferredElements.end());
                std::set<std::string> opposedElements(method.opposedElements.begin(),
                    method.opposedElements.end());
                std::set<std::string> preferredTagSet(method.preferredTags.begin(),
                    method.preferredTags.end());
                std::set<std::string> opposedTagSet(method.opposedTags.begin(),
                    method.opposedTags.end());
                const auto hasTag = [&method](const std::string& tag) {
                    return std::find(method.tags.begin(), method.tags.end(), tag) !=
                        method.tags.end();
                };
                if (!method.requirements.elements.empty() ||
                    preferredSet != fireLife || preferredElements != fireLife ||
                    preferredTagSet != fireLife ||
                    opposedSet != waterIce || opposedElements != waterIce ||
                    opposedTagSet != waterIce ||
                    !hasTag("fire") || !hasTag("life") || !hasTag("blood"))
                    throw std::runtime_error(
                        "Blood method does not satisfy locked option B: " + method.id);
                const auto layerValue = [&method](const std::string& layer) {
                    const auto found = method.layerMultipliers.find(layer);
                    return found != method.layerMultipliers.end()
                        ? found->second : 1.0;
                };
                const auto timeValue = [&method](const std::string& time) {
                    const auto found = method.timeMultipliers.find(time);
                    return found != method.timeMultipliers.end()
                        ? found->second : 1.0;
                };
                const auto penaltyAt = [&method](const char* id) {
                    const auto found = method.hazardPenalties.find(id);
                    return found == method.hazardPenalties.end() ? 0.0 : found->second;
                };
                const auto resistanceAt = [&method](const char* id) {
                    const auto found = method.hazardResistances.find(id);
                    return found == method.hazardResistances.end() ? 0.0 : found->second;
                };
                const bool lifeHazardShape =
                    penaltyAt("spore") > 1.0 || penaltyAt("poison_mist") > 1.0 ||
                    penaltyAt("disease") > 1.0 || penaltyAt("blight_mold") > 1.0;
                const bool lifeResistanceShape =
                    resistanceAt("spore") > 0.0 || resistanceAt("poison_mist") > 0.0 ||
                    resistanceAt("disease") > 0.0 || resistanceAt("blight_mold") > 0.0;
                if (layerValue("cave") < 1.0 || layerValue("surface") < 1.0 ||
                    layerValue("peak") >= 1.0 ||
                    timeValue("dawn") <= timeValue("night") ||
                    timeValue("day") <= timeValue("night") ||
                    method.sunlightAffinity <= 0.0 || method.yangAffinity <= 0.0 ||
                    method.yinAffinity >= 0.0 ||
                    penaltyAt("heat") <= 1.0 || penaltyAt("lava") <= 1.0 ||
                    !lifeHazardShape ||
                    resistanceAt("heat") <= 0.0 || resistanceAt("lava") <= 0.0 ||
                    !lifeResistanceShape)
                    throw std::runtime_error(
                        "Blood method environment does not satisfy option B: " +
                        method.id);
            }
        }
        for (const auto& technique : techniques) {
            requireKnown(elementIds, technique.elementId, "technique element");
            requireKnown(combatStyleIds, technique.combatStyleId, "technique combat style");
            if (technique.requiredStyleLevel < 0)
                throw std::runtime_error("Technique style level cannot be negative: " + technique.id);
            if (technique.requiredStyleLevel > 0 && technique.combatStyleId.empty())
                throw std::runtime_error("Style-gated technique needs a combatStyleId: " + technique.id);
            for (const auto& [attributeId, value] : technique.requirements.attributes) {
                (void)value;
                requireKnown(attributeIds, attributeId, "technique requirement");
            }
            for (const auto& elementId : technique.requirements.elements) requireKnown(elementIds, elementId, "technique element");
            for (const auto& nodeId : technique.requirements.anatomyNodes) requireKnown(anatomyNodeIds, nodeId, "technique anatomy");
            for (const auto& nodeId : technique.combatAnatomyNodes) requireKnown(anatomyNodeIds, nodeId, "technique combat anatomy");
            for (const auto& [nodeId, bonus] : technique.targetingBonuses) {
                (void)bonus;
                requireKnown(anatomyNodeIds, nodeId, "technique targeting bonus");
            }
            for (const auto& [attributeId, rate] : technique.attributeXpPerHour) {
                (void)rate;
                if (attributeId == "visual_perception" || attributeId == "auditory_perception" ||
                    attributeId == "soul_sea") continue;
                requireKnown(attributeIds, attributeId, "technique XP attribute");
            }
        }
        for (const auto& skill : utilitySkills) requireKnown(attributeIds, skill.attribute, "utility skill attribute");
        for (const auto& activity : activities) {
            for (const auto& attributeId : activity.attributeIds) requireKnown(attributeIds, attributeId, "activity attribute");
            for (const auto& [attributeId, rate] : activity.attributeXpPerHour) {
                (void)rate;
                if (attributeId == "visual_perception" || attributeId == "auditory_perception" ||
                    attributeId == "soul_sea") continue;
                requireKnown(attributeIds, attributeId, "activity XP attribute");
            }
            requireKnown(organizationIds, activity.organizationId, "activity organization");
        }
        for (const auto& building : buildings) {
            for (const auto& activityId : building.serviceActivityIds) requireKnown(activityIds, activityId, "building service activity");
        }
        for (const auto& style : combatStyles) {
            for (const auto& unlock : style.unlocks) {
                const auto technique = std::find_if(techniques.begin(), techniques.end(),
                    [&unlock](const auto& entry) { return entry.id == unlock.techniqueId; });
                if (technique == techniques.end())
                    throw std::runtime_error("Unknown combat style unlock technique: " + unlock.techniqueId);
                if (technique->combatStyleId != style.id)
                    throw std::runtime_error("Combat style unlock technique has a different style: " +
                        unlock.techniqueId + " / " + style.id);
                if (unlock.level > technique->requiredStyleLevel)
                    throw std::runtime_error("Combat style unlock level exceeds technique requirement: " +
                        unlock.techniqueId);
            }
        }
        for (const auto& worldTemplate : worldTemplates) {
            for (const auto& raceId : worldTemplate.raceIds) requireKnown(raceIds, raceId, "world template race");
        }
        std::set<std::string> buildingDefinitionIds;
        for (const auto& building : buildings) buildingDefinitionIds.insert(building.id);
        for (const auto& town : towns) {
            requireKnown(townTierIds, town.tierId, "town tier");
            const auto tier = std::find_if(townTiers.begin(), townTiers.end(),
                [&town](const auto& entry) { return entry.id == town.tierId; });
            if (tier == townTiers.end())
                throw std::runtime_error("Town tier is missing: " + town.tierId);
            if (town.population > 0 &&
                (town.population < tier->populationMinimum || town.population > tier->populationMaximum))
                throw std::runtime_error("Town population is outside its tier range: " + town.id);
            for (const auto& activityId : town.jobBoardActivityIds) {
                requireKnown(activityIds, activityId, "town job board activity");
                const auto activity = std::find_if(activities.begin(), activities.end(),
                    [&activityId](const auto& entry) { return entry.id == activityId; });
                if (activity != activities.end() && activity->jobClass == "mortal" &&
                    (activity->completionSpiritStoneReward > 0 ||
                     activity->spiritStoneRewardPerHour > 0.0))
                    throw std::runtime_error("Mortal job board job rewards spirit stones: " + activityId);
                if (activity != activities.end() && activity->personalOnly)
                    throw std::runtime_error("Personal-only job cannot appear on civic board: " + activityId);
                if (activity != activities.end() && !activity->jobBoard)
                    throw std::runtime_error("Non-job activity appears on civic board: " + activityId);
            }
            std::set<std::string> townNpcIds;
            for (const auto& npc : town.npcs) townNpcIds.insert(npc.id);
            std::set<std::string> townBuildingIds;
            int privateCultivatorVendors = 0;
            for (const auto& building : town.buildings) {
                townBuildingIds.insert(building.id);
                requireKnown(buildingDefinitionIds, building.buildingId, "town building definition");
                requireKnown(townNpcIds, building.npcId, "town service NPC");
                for (const auto& activityId : building.activityIds)
                    requireKnown(activityIds, activityId, "town building activity");
                if (!tier->allowedServiceTypes.empty() &&
                    std::find(tier->allowedServiceTypes.begin(), tier->allowedServiceTypes.end(),
                        building.serviceType) == tier->allowedServiceTypes.end())
                    throw std::runtime_error("Building service is not allowed by town tier: " +
                        town.id + " / " + building.serviceType);
                if (building.marketClass != "public_mortal" &&
                    building.marketClass != "private_cultivator" &&
                    building.marketClass != "cultivator_public" &&
                    building.marketClass != "exchange" &&
                    building.marketClass != "service")
                    throw std::runtime_error("Invalid building marketClass: " + building.id);
                if (building.marketClass == "private_cultivator") ++privateCultivatorVendors;
                if (building.marketClass == "public_mortal") {
                    for (const auto currency : building.acceptedCurrencies)
                        if (currency != core::Currency::Gold)
                            throw std::runtime_error("Public mortal shop accepts non-gold currency: " +
                                building.id);
                }
            }
            if (privateCultivatorVendors > tier->maxPrivateCultivatorVendors)
                throw std::runtime_error("Too many private cultivator vendors in town: " + town.id);
            int personalCultivatorJobs = 0;
            for (const auto& npc : town.npcs) {
                if (!npc.buildingId.empty()) requireKnown(townBuildingIds, npc.buildingId, "town NPC building");
                for (const auto& [styleId, level] : npc.combatStyleLevels) {
                    requireKnown(combatStyleIds, styleId, "NPC combat style");
                    if (level < 0)
                        throw std::runtime_error("NPC combat style level cannot be negative: " + npc.id);
                }
                for (const auto& offer : npc.combatStyleOffers) {
                    requireKnown(combatStyleIds, offer.styleId, "NPC combat style offer");
                    if (offer.maximumRank < 0 || offer.trainingCostPerHour < 0 ||
                        offer.baseLessonCost < 0)
                        throw std::runtime_error("Invalid combat style training offer: " + npc.id);
                    const auto style = std::find_if(combatStyles.begin(), combatStyles.end(),
                        [&offer](const auto& entry) { return entry.id == offer.styleId; });
                    if (style != combatStyles.end()) {
                        const bool elemental = style->category == "elemental";
                        if (!tier->allowedStyleCategories.empty() &&
                            std::find(tier->allowedStyleCategories.begin(),
                                tier->allowedStyleCategories.end(), style->category) ==
                                tier->allowedStyleCategories.end())
                            throw std::runtime_error("Combat style category is not allowed by town tier: " +
                                town.id + " / " + offer.styleId);
                        const int rankCap = elemental ? tier->maxElementalStyleRank : tier->maxStyleRank;
                        if (rankCap > 0 && offer.maximumRank > rankCap)
                            throw std::runtime_error("Trainer rank exceeds town tier cap: " +
                                npc.id + " / " + offer.styleId);
                    }
                }
                for (const auto& activityId : npc.offeredActivityIds) {
                    requireKnown(activityIds, activityId, "NPC offered activity");
                    const auto activity = std::find_if(activities.begin(), activities.end(),
                        [&activityId](const auto& entry) { return entry.id == activityId; });
                    if (activity != activities.end() && activity->jobClass == "cultivator")
                        ++personalCultivatorJobs;
                }
                for (const auto& offer : npc.methodOffers)
                    requireKnown(methodIds, offer.methodId, "NPC method offer");
                std::set<std::string> offeredTechniqueIds;
                for (const auto& offer : npc.techniqueOffers) {
                    const auto offered = std::find_if(techniques.begin(), techniques.end(),
                        [&offer](const auto& entry) { return entry.id == offer.techniqueId; });
                    if (offered == techniques.end())
                        throw std::runtime_error("NPC technique offer references unknown technique: " +
                                                 npc.id + " / " + offer.techniqueId);
                    if (!offered->combatStyleId.empty())
                        throw std::runtime_error("NPC technique offer cannot teach style-gated technique: " +
                                                 npc.id + " / " + offer.techniqueId);
                    if (!offeredTechniqueIds.insert(offer.techniqueId).second)
                        throw std::runtime_error("NPC has duplicate technique offer: " +
                                                 npc.id + " / " + offer.techniqueId);
                    if (offer.price < 0 || offer.minimumFavor < 0)
                        throw std::runtime_error("NPC technique offer values cannot be negative: " +
                                                 npc.id + " / " + offer.techniqueId);
                }
            }
            if (personalCultivatorJobs > tier->maxPersonalCultivatorJobs)
                throw std::runtime_error("Too many personal cultivator jobs in town: " + town.id);
        }
        attributes_ = std::move(attributes);
        grades_ = std::move(grades);
        races_ = std::move(races);
        backgrounds_ = std::move(backgrounds);
        elements_ = std::move(elements);
        anatomyNodes_ = std::move(anatomyNodes);
        toxinTypes_ = std::move(toxinTypes);
        methods_ = std::move(methods);
        techniques_ = std::move(techniques);
        combatStyles_ = std::move(combatStyles);
        weaponProfiles_ = std::move(weaponProfiles);
        utilitySkills_ = std::move(utilitySkills);
        organizations_ = std::move(organizations);
        relationshipStates_ = std::move(relationshipStates);
        activities_ = std::move(activities);
        farmCrops_ = std::move(farmCrops);
        recipes_ = std::move(recipes);
        buildings_ = std::move(buildings);
        worldTemplates_ = std::move(worldTemplates);
        townTiers_ = std::move(townTiers);
        // Generated route waystations (Phase I geography): long inter-city
        // roads gain rest stops every legMinutes so journeys segment into
        // travelable hops ending at a stop, never one huge lump. Stops are
        // cumulative from the route's first town; the existing road-segment
        // accounting handles travel in either direction.
        {
            std::set<std::string> locationIds;
            for (const auto& known : locations) locationIds.insert(known.id);
            for (const auto& town : towns) {
                for (const auto& [destId, hours] : town.travelHours) {
                    const TownDefinition* dest = nullptr;
                    for (const auto& candidate : towns)
                        if (candidate.id == destId) dest = &candidate;
                    if (dest == nullptr) continue;
                    // Only adjacent jurisdiction tiers gain road stops; longer
                    // leaps chain through the intermediate seats.
                    const auto tierIndexOf = [this](const std::string& tierId) {
                        for (std::size_t i = 0; i < townTiers_.size(); ++i)
                            if (townTiers_[i].id == tierId) return static_cast<int>(i);
                        return -1;
                    };
                    const int fromTier = tierIndexOf(town.tierId);
                    const int toTier = tierIndexOf(dest->tierId);
                    if (fromTier < 0 || toTier < 0 ||
                        std::abs(fromTier - toTier) != 1)
                        continue;
                    // Both directions get their own stop set (locations are
                    // scoped to their origin town for travel listing).
                    const TownDefinition& from = town;
                    const TownDefinition& to = *dest;
                    const int totalMinutes = hours * 60;
                    if (totalMinutes <= 2880) continue;
                    const int legMinutes = totalMinutes <= 200 * 60 ? 1440 : 7200;
                    int stopIndex = 0;
                    for (int cumulative = legMinutes; cumulative < totalMinutes;
                         cumulative += legMinutes) {
                        ++stopIndex;
                        LocationDefinition stop;
                        stop.id = "way_" + from.id + "_" + to.id + "_" +
                            std::to_string(stopIndex);
                        if (locationIds.contains(stop.id)) continue;
                        stop.name = "Milepost " + std::to_string(stopIndex) + " Resthouse";
                        stop.townId = from.id;
                        stop.kind = "waystation";
                        stop.ambientQi = from.ambientQi +
                            (to.ambientQi - from.ambientQi) *
                                (static_cast<double>(cumulative) / totalMinutes);
                        stop.travelMinutes = cumulative;
                        stop.travelHours = cumulative / 60;
                        stop.routeToTownId = to.id;
                        stop.activities = {"camp"};
                        locations.push_back(std::move(stop));
                        locationIds.insert(stop.id);
                    }
                }
            }
        }
        // Physical-town layer: interior templates and schematic in-town maps.
        // Buildings gain doors, access hours, an interior, and a grid footprint;
        // towns gain a complete cell grid (authored maps override, the rest are
        // laid out deterministically from their building list).
        std::vector<TownInteriorDefinition> townInteriors;
        {
            std::set<std::string> interiorIds;
            for (const auto& item : townInteriorsJson.at("interiors")) {
                TownInteriorDefinition interior;
                interior.id = item.at("id").get<std::string>();
                requireUnique(interiorIds, interior.id, "town interior");
                interior.name = item.value("name", interior.id);
                std::set<std::string> roomIds;
                for (const auto& roomJson : item.at("rooms")) {
                    InteriorRoomDefinition room;
                    room.id = roomJson.at("id").get<std::string>();
                    requireUnique(roomIds, room.id, "interior room");
                    room.name = roomJson.value("name", room.id);
                    room.kind = roomJson.value("kind", std::string{"shopfront"});
                    room.gridX = roomJson.value("x", 0);
                    room.gridY = roomJson.value("y", 0);
                    room.width = std::max(1, roomJson.value("w", 1));
                    room.height = std::max(1, roomJson.value("h", 1));
                    room.doorIds = stringArray(roomJson, "doorIds");
                    room.npcSlots = stringArray(roomJson, "npcSlots");
                    if (roomJson.contains("containers")) {
                        for (const auto& containerJson : roomJson.at("containers")) {
                            InteriorContainerDefinition container;
                            container.id = containerJson.at("id").get<std::string>();
                            container.name = containerJson.value("name", container.id);
                            container.lockLevel = std::max(0,
                                containerJson.value("lockLevel", 0));
                            container.lootTableId = containerJson.value("lootTableId",
                                std::string{});
                            container.containerProfileId = containerJson.value("containerProfileId",
                                std::string{});
                            container.gold = std::max(0, containerJson.value("gold", 0));
                            room.containers.push_back(std::move(container));
                        }
                    }
                    interior.rooms.push_back(std::move(room));
                }
                if (interior.rooms.empty())
                    throw std::runtime_error("Town interior has no rooms: " + interior.id);
                townInteriors.push_back(std::move(interior));
            }
        }
        {
            std::unordered_map<std::string, const json*> explicitMaps;
            for (const auto& mapJson : townMapsJson.at("maps"))
                explicitMaps[mapJson.at("townId").get<std::string>()] = &mapJson;

            const auto interiorForService = [](const std::string& service) {
                if (service == "tavern") return std::string{"tavern_interior"};
                if (service == "clinic") return std::string{"clinic_interior"};
                if (service == "training_arena") return std::string{"arena_interior"};
                if (service == "mission_hall") return std::string{"mission_hall_interior"};
                if (service == "town_hall") return std::string{"town_hall_interior"};
                if (service == "farm") return std::string{"farmhouse_interior"};
                if (service == "library") return std::string{"library_interior"};
                if (service == "cultivation_chamber")
                    return std::string{"cultivation_chamber_interior"};
                if (service == "spirit_forge") return std::string{"forge_interior"};
                if (service == "residence") return std::string{"farmhouse_interior"};
                if (service == "organization_hall") return std::string{"town_hall_interior"};
                return std::string{"shop_interior"};
            };
            const auto exteriorForService = [](const std::string& service) {
                if (service == "tavern") return std::string{"tavern"};
                if (service == "clinic") return std::string{"clinic"};
                if (service == "training_arena") return std::string{"arena"};
                if (service == "town_hall" || service == "mission_hall")
                    return std::string{"hall"};
                if (service == "organization_hall") return std::string{"hall"};
                if (service == "residence") return std::string{"house"};
                if (service == "farm") return std::string{"farm"};
                if (service == "library") return std::string{"library"};
                return std::string{"shop"};
            };

            for (auto& town : towns) {
                for (auto& building : town.buildings) {
                    if (building.exteriorKind.empty())
                        building.exteriorKind = exteriorForService(building.serviceType);
                    if (building.interiorId.empty())
                        building.interiorId = interiorForService(building.serviceType);
                    if (building.doors.empty()) {
                        TownDoorDefinition front;
                        front.id = "front";
                        front.kind = "front";
                        front.access = "public";
                        front.openHour = building.openHour;
                        front.closeHour = building.closeHour;
                        building.doors.push_back(std::move(front));
                        TownDoorDefinition back;
                        back.id = "back";
                        back.kind = "back";
                        back.access = "restricted";
                        back.lockLevel = 2;
                        back.openHour = building.openHour;
                        back.closeHour = building.closeHour;
                        back.alarm = true;
                        building.doors.push_back(std::move(back));
                    }
                }

                const auto mapIt = explicitMaps.find(town.id);
                bool generated = false;
                if (mapIt != explicitMaps.end()) {
                    const json& mapJson = *mapIt->second;
                    town.mapWidth = std::max(6, mapJson.value("width", town.mapWidth));
                    town.mapHeight = std::max(6, mapJson.value("height", town.mapHeight));
                    if (mapJson.contains("buildings")) {
                        for (const auto& placement : mapJson.at("buildings")) {
                            const std::string buildingId =
                                placement.at("id").get<std::string>();
                            for (auto& building : town.buildings) {
                                if (building.id != buildingId) continue;
                                building.gridX = placement.value("x", building.gridX);
                                building.gridY = placement.value("y", building.gridY);
                                building.width = std::max(1, placement.value("w", building.width));
                                building.height = std::max(1,
                                    placement.value("h", building.height));
                                building.exteriorKind = placement.value("exteriorKind",
                                    building.exteriorKind);
                                building.access = placement.value("access", building.access);
                                building.openHour = placement.value("openHour",
                                    building.openHour);
                                building.closeHour = placement.value("closeHour",
                                    building.closeHour);
                                building.interiorId = placement.value("interiorId",
                                    building.interiorId);
                                if (placement.contains("doors")) {
                                    building.doors.clear();
                                    for (const auto& doorJson : placement.at("doors")) {
                                        TownDoorDefinition door;
                                        door.id = doorJson.at("id").get<std::string>();
                                        door.kind = doorJson.value("kind",
                                            std::string{"front"});
                                        door.lockLevel = std::max(0,
                                            doorJson.value("lockLevel", 0));
                                        door.keyItemId = doorJson.value("keyItemId",
                                            std::string{});
                                        door.access = doorJson.value("access",
                                            std::string{"public"});
                                        door.openHour = doorJson.value("openHour",
                                            building.openHour);
                                        door.closeHour = doorJson.value("closeHour",
                                            building.closeHour);
                                        door.alarm = doorJson.value("alarm", false);
                                        building.doors.push_back(std::move(door));
                                    }
                                }
                            }
                        }
                    }
                    // Start from open streets and overlay authored features.
                    town.mapCells.clear();
                    for (int y = 0; y < town.mapHeight; ++y)
                        for (int x = 0; x < town.mapWidth; ++x)
                            town.mapCells.push_back({x, y, "street", ""});
                    if (mapJson.contains("cells")) {
                        for (const auto& cellJson : mapJson.at("cells")) {
                            const int x = cellJson.value("x", -1);
                            const int y = cellJson.value("y", -1);
                            if (x < 0 || y < 0 || x >= town.mapWidth || y >= town.mapHeight)
                                throw std::runtime_error("Town map cell out of bounds: " +
                                    town.id);
                            for (auto& cell : town.mapCells)
                                if (cell.gridX == x && cell.gridY == y) {
                                    cell.kind = cellJson.value("kind", cell.kind);
                                    break;
                                }
                        }
                    }
                } else {
                    std::string profile;
                    if (!systems::TownLayoutEngine::fillerProfileFor(
                            town, biomes, profile))
                        throw std::runtime_error(
                            "Town layoutBiome is unknown: " + town.layoutBiome +
                            " (" + town.id + ")");
                    const registry::TownTierDefinition* tierPtr = nullptr;
                    for (const auto& candidate : townTiers_)
                        if (candidate.id == town.tierId) tierPtr = &candidate;
                    systems::TownLayoutContext context{towns, biomes, tierPtr, profile};
                    // Reserve one ordinary residence-sized map lot for every
                    // property sold in this town. Synthetic property entries
                    // flow through the same placement, walking, and door code
                    // as other buildings without becoming NPC homes.
                    for (const auto& property : properties) {
                        if (property.townId != town.id) continue;
                        registry::TownBuildingDefinition lot;
                        lot.id = "property:" + property.id;
                        lot.buildingId = "property_lot";
                        lot.name = property.name;
                        lot.serviceType = "property_lot";
                        lot.access = "public";
                        lot.openHour = 0;
                        lot.closeHour = 24;
                        lot.exteriorKind = "residence";
                        lot.interiorId = "farmhouse_interior";
                        registry::TownDoorDefinition door;
                        door.id = "front";
                        door.kind = "front";
                        door.access = "public";
                        door.openHour = 0;
                        door.closeHour = 24;
                        lot.doors.push_back(std::move(door));
                        town.buildings.push_back(std::move(lot));
                    }
                    const auto layoutResult =
                        systems::TownLayoutEngine::generate(town, context);
                    generated = !layoutResult.usedFallback;
                }
                if (!generated) {
                    // Gates on the east and west road, and a small plaza
                    // (explicit maps and the engine's legacy fallback).
                    for (auto& cell : town.mapCells) {
                        if ((cell.gridX == 0 || cell.gridX == town.mapWidth - 1) &&
                            cell.gridY == town.mapHeight / 2)
                            cell.kind = "gate";
                        if (cell.gridX == town.mapWidth / 2 && cell.gridY == town.mapHeight / 2 &&
                            cell.kind == "street")
                            cell.kind = "plaza";
                    }
                }
                // Stamp building footprints last so placements always win.
                for (const auto& building : town.buildings) {
                    for (int y = building.gridY; y < building.gridY + building.height; ++y) {
                        for (int x = building.gridX; x < building.gridX + building.width; ++x) {
                            if (x < 0 || y < 0 || x >= town.mapWidth || y >= town.mapHeight)
                                throw std::runtime_error(
                                    "Town building outside the map: " + building.id);
                            for (auto& cell : town.mapCells)
                                if (cell.gridX == x && cell.gridY == y) {
                                    if (cell.kind == "building" && cell.buildingId != building.id)
                                        throw std::runtime_error(
                                            "Town buildings overlap: " + building.id);
                                    cell.kind = "building";
                                    cell.buildingId = building.id;
                                }
                        }
                    }
                }
                // Every building needs a walkable orthogonal door cell
                // (canonical south-first approach; diagonals do not count).
                for (auto& building : town.buildings) {
                    for (auto& door : building.doors) {
                        if (door.kind == "front") {
                            door.openHour = building.openHour;
                            door.closeHour = building.closeHour;
                        }
                    }
                    int approachX = -1;
                    int approachY = -1;
                    if (!systems::TownMapEngine::doorApproach(town, building,
                                                              approachX, approachY))
                        throw std::runtime_error("Town building has no street access: " +
                            building.id);
                }
            }
        }
        towns_ = std::move(towns);
        townInteriors_ = std::move(townInteriors);
        locations_ = std::move(locations);
        biomes_ = std::move(biomes);
        hazards_ = std::move(hazards);
        quests_ = std::move(quests);
        properties_ = std::move(properties);
        facilities_ = std::move(facilities);
        enemies_ = std::move(enemies);
        lootTables_ = std::move(lootTables);
        hiddenSites_ = std::move(hiddenSites);
        animals_ = std::move(animals);
        cookingRecipes_ = std::move(cookingRecipes);
        spiritualRootRules_ = std::move(rootRules);
        realms_ = std::move(realms);
        {
            std::set<std::string> organizationIds;
            for (const auto& organization : organizations_)
                organizationIds.insert(organization.id);
            std::set<std::string> lootTableIds;
            for (const auto& table : lootTables_) lootTableIds.insert(table.id);
            std::set<std::string> knownServices{"residence", "farm"};
            for (const auto& tier : townTiers_)
                for (const auto& service : tier.allowedServiceTypes)
                    knownServices.insert(service);
            std::set<std::string> roleIds;
            for (const auto& role : populace_.roles) {
                requireUnique(roleIds, role.id, "populace role");
                if (!role.lootTableId.empty() && !lootTableIds.count(role.lootTableId))
                    throw std::runtime_error("Populace role references unknown loot table: " +
                                             role.lootTableId);
                if (!role.organizationPolicy.empty() &&
                    role.organizationPolicy != "auto" &&
                    !organizationIds.count(role.organizationPolicy))
                    throw std::runtime_error(
                        "Populace role references unknown organization: " +
                        role.organizationPolicy);
                for (const auto& service : role.workplaceServices)
                    if (!knownServices.count(service))
                        throw std::runtime_error(
                            "Populace role references unknown service type: " + service);
                if (role.workStartHour < 0 || role.workStartHour > 24 ||
                    role.workEndHour < 0 || role.workEndHour > 24 ||
                    role.wealthMin < 0 || role.wealthMax < role.wealthMin)
                    throw std::runtime_error("Populace role has invalid numbers: " +
                                             role.id);
            }
            for (const auto& [tierId, counts] : populace_.tierDefaults)
                for (const auto& [roleId, count] : counts)
                    if (!roleIds.count(roleId) || count < 0)
                        throw std::runtime_error("Populace tierDefaults reference "
                                                 "unknown role: " +
                                                 roleId);
            for (const auto& [townId, override] : populace_.townOverrides) {
                (void)townId;
                for (const auto& [roleId, count] : override.counts)
                    if (!roleIds.count(roleId) || count < 0)
                        throw std::runtime_error("Populace town override references "
                                                 "unknown role: " +
                                                 roleId);
                for (const auto& [roleId, orgId] : override.organizations)
                    if (!roleIds.count(roleId) ||
                        (!orgId.empty() && orgId != "auto" &&
                         !organizationIds.count(orgId)))
                        throw std::runtime_error(
                            "Populace town override references unknown "
                            "organization: " +
                            orgId);
            }
        }
        auto parseBandWeights = [](const json& node) {
            std::unordered_map<std::string, double> weights;
            if (node.is_object()) {
                for (const auto& [band, value] : node.items()) {
                    if (!isPowerBandName(band) || band.empty())
                        throw std::runtime_error("Unknown power band in weights: " + band);
                    const double weight = value.get<double>();
                    if (!std::isfinite(weight) || weight < 0.0)
                        throw std::runtime_error("Invalid power band weight: " + band);
                    weights[band] = weight;
                }
            }
            return weights;
        };
        {
            json scaleJson;
            if (readOptionalJson(dataDirectory + "/item_power_scale.json", scaleJson)) {
                if (scaleJson.value("schemaVersion", 0) != 1)
                    throw std::runtime_error("Unsupported schemaVersion in item_power_scale.json");
                if (scaleJson.contains("thresholds")) {
                    const auto& t = scaleJson.at("thresholds");
                    powerScale_.thresholds.badBelow =
                        t.value("badBelow", powerScale_.thresholds.badBelow);
                    powerScale_.thresholds.rareFrom =
                        t.value("rareFrom", powerScale_.thresholds.rareFrom);
                    powerScale_.thresholds.legendaryFrom =
                        t.value("legendaryFrom", powerScale_.thresholds.legendaryFrom);
                    if (!(powerScale_.thresholds.badBelow < powerScale_.thresholds.rareFrom &&
                          powerScale_.thresholds.rareFrom < powerScale_.thresholds.legendaryFrom))
                        throw std::runtime_error(
                            "item_power_scale.json thresholds must be increasing");
                }
                if (scaleJson.contains("metricBaselines")) {
                    for (const auto& [key, arr] : scaleJson.at("metricBaselines").items()) {
                        std::vector<double> values;
                        for (const auto& v : arr) {
                            const double value = v.get<double>();
                            if (!std::isfinite(value) || value <= 0.0)
                                throw std::runtime_error(
                                    "Invalid baseline in item_power_scale.json: " + key);
                            values.push_back(value);
                        }
                        if (values.empty())
                            throw std::runtime_error("Empty baseline in item_power_scale.json: " + key);
                        powerScale_.metricBaselines[key] = std::move(values);
                    }
                }
                if (scaleJson.contains("valueBaselines")) {
                    for (const auto& [key, v] : scaleJson.at("valueBaselines").items()) {
                        const double value = v.get<double>();
                        if (!std::isfinite(value) || value <= 0.0)
                            throw std::runtime_error(
                                "Invalid value baseline in item_power_scale.json: " + key);
                        powerScale_.valueBaselines[key] = value;
                    }
                }
                powerScale_.loaded = true;
            }
        }
        {
            json budgetsJson;
            if (readOptionalJson(dataDirectory + "/item_budgets.json", budgetsJson)) {
                if (budgetsJson.value("schemaVersion", 0) != 1)
                    throw std::runtime_error("Unsupported schemaVersion in item_budgets.json");
                std::set<std::string> budgetIds;
                for (const auto& item : budgetsJson.at("budgets")) {
                    ItemBudgetDefinition budget;
                    budget.id = item.at("id").get<std::string>();
                    requireUnique(budgetIds, budget.id, "item budget");
                    budget.tierMin = std::max(0, item.value("tierMin", 0));
                    budget.tierMax = std::max(budget.tierMin, item.value("tierMax", budget.tierMin));
                    if (item.contains("bandWeights"))
                        budget.bandWeights = parseBandWeights(item.at("bandWeights"));
                    budget.minBand = item.value("minBand", std::string{});
                    budget.maxBand = item.value("maxBand", std::string{});
                    if (!isPowerBandName(budget.minBand) || !isPowerBandName(budget.maxBand))
                        throw std::runtime_error("Invalid band name in item budget: " + budget.id);
                    if (!budget.minBand.empty() && !budget.maxBand.empty() &&
                        bandNameRank(budget.minBand) > bandNameRank(budget.maxBand))
                        throw std::runtime_error("Impossible band range in item budget: " + budget.id);
                    budget.maxNormalizedValue =
                        std::max(0.0, item.value("maxNormalizedValue", 0.0));
                    budget.categories = stringArray(item, "categories");
                    budget.powerClasses = stringArray(item, "powerClasses");
                    budget.combatStyles = stringArray(item, "combatStyles");
                    budget.excludedIds = stringArray(item, "excludedIds");
                    budget.featuredIds = stringArray(item, "featuredIds");
                    budget.techniqueCount = std::max(0, item.value("techniqueCount", 3));
                    budget.guaranteedBand = item.value("guaranteedBand", std::string{});
                    if (!isPowerBandName(budget.guaranteedBand))
                        throw std::runtime_error("Invalid guaranteedBand in item budget: " + budget.id);
                    budget.guaranteedSlots = std::max(0, item.value("guaranteedSlots", 0));
                    budget.allowWeapon = item.value("allowWeapon", true);
                    budget.allowArmor = item.value("allowArmor", true);
                    budget.includeManuals = item.value("includeManuals", false);
                    itemBudgets_.push_back(std::move(budget));
                }
            }
        }
        {
            json profilesJson;
            if (readOptionalJson(dataDirectory + "/shop_profiles.json", profilesJson)) {
                if (profilesJson.value("schemaVersion", 0) != 1)
                    throw std::runtime_error("Unsupported schemaVersion in shop_profiles.json");
                std::set<std::string> profileIds;
                for (const auto& item : profilesJson.at("profiles")) {
                    ShopProfileDefinition profile;
                    profile.id = item.at("id").get<std::string>();
                    requireUnique(profileIds, profile.id, "shop profile");
                    profile.includeCategories = stringArray(item, "includeCategories");
                    profile.excludeCategories = stringArray(item, "excludeCategories");
                    if (item.contains("bandWeights"))
                        profile.bandWeights = parseBandWeights(item.at("bandWeights"));
                    profile.minBand = item.value("minBand", std::string{});
                    profile.maxBand = item.value("maxBand", std::string{});
                    if (!isPowerBandName(profile.minBand) || !isPowerBandName(profile.maxBand))
                        throw std::runtime_error("Invalid band name in shop profile: " + profile.id);
                    profile.minItems = std::max(0, item.value("minItems", 0));
                    profile.maxItems = std::max(profile.minItems, item.value("maxItems", 6));
                    profile.maxNormalizedValue =
                        std::max(0.0, item.value("maxNormalizedValue", 0.0));
                    profile.requireShopEligible = item.value("requireShopEligible", true);
                    profile.includeGenerated = item.value("includeGenerated", true);
                    profile.itemBudgetId = item.value("itemBudgetId", std::string{});
                    profile.tierMin = std::max(0, item.value("tierMin", 0));
                    profile.tierMax = std::max(profile.tierMin, item.value("tierMax", 12));
                    profile.capByTownTier = item.value("capByTownTier", true);
                    shopProfiles_.push_back(std::move(profile));
                }
            }
        }
        {
            json profilesJson;
            if (readOptionalJson(dataDirectory + "/container_profiles.json", profilesJson)) {
                if (profilesJson.value("schemaVersion", 0) != 1)
                    throw std::runtime_error("Unsupported schemaVersion in container_profiles.json");
                std::set<std::string> profileIds;
                for (const auto& item : profilesJson.at("profiles")) {
                    ContainerProfileDefinition profile;
                    profile.id = item.at("id").get<std::string>();
                    requireUnique(profileIds, profile.id, "container profile");
                    profile.tierOffset = item.value("tierOffset", 0);
                    profile.minTier = std::max(0, item.value("minTier", 0));
                    profile.maxTier = std::max(profile.minTier, item.value("maxTier", 12));
                    profile.itemBudgetId = item.value("itemBudgetId", std::string{});
                    profile.maxRolls = std::max(0, item.value("maxRolls", 4));
                    profile.sourceTierMode = item.value("sourceTierMode", std::string{"site"});
                    if (profile.sourceTierMode != "site" && profile.sourceTierMode != "town" &&
                        profile.sourceTierMode != "fixed")
                        throw std::runtime_error("Invalid sourceTierMode in container profile: " +
                                                 profile.id);
                    containerProfiles_.push_back(std::move(profile));
                }
            }
        }
        {
            json poolsJson;
            if (readOptionalJson(dataDirectory + "/gathering_pools.json", poolsJson)) {
                if (poolsJson.value("schemaVersion", 0) != 1)
                    throw std::runtime_error("Unsupported schemaVersion in gathering_pools.json");
                std::set<std::string> poolIds;
                for (const auto& item : poolsJson.at("pools")) {
                    GatheringPoolDefinition pool;
                    pool.id = item.at("id").get<std::string>();
                    requireUnique(poolIds, pool.id, "gathering pool");
                    pool.tags = stringArray(item, "tags");
                    pool.anyTags = stringArray(item, "anyTags");
                    pool.excludedTags = stringArray(item, "excludedTags");
                    pool.categories = stringArray(item, "categories");
                    pool.powerClasses = stringArray(item, "powerClasses");
                    pool.tierMin = std::max(0, item.value("tierMin", 0));
                    pool.tierMax = std::max(pool.tierMin, item.value("tierMax", 12));
                    if (item.contains("bandWeights"))
                        pool.bandWeights = parseBandWeights(item.at("bandWeights"));
                    pool.minBand = item.value("minBand", std::string{});
                    pool.maxBand = item.value("maxBand", std::string{});
                    if (!isPowerBandName(pool.minBand) || !isPowerBandName(pool.maxBand))
                        throw std::runtime_error("Invalid band name in gathering pool: " + pool.id);
                    if (!pool.minBand.empty() && !pool.maxBand.empty() &&
                        bandNameRank(pool.minBand) > bandNameRank(pool.maxBand))
                        throw std::runtime_error("Impossible band range in gathering pool: " +
                            pool.id);
                    pool.maxNormalizedValue =
                        std::max(0.0, item.value("maxNormalizedValue", 0.0));
                    pool.requireShopEligible = item.value("requireShopEligible", true);
                    pool.excludeUnique = item.value("excludeUnique", true);
                    pool.allowGenerated = item.value("allowGenerated", true);
                    pool.minAbundance = std::max(0.01, item.value("minAbundance", 0.5));
                    pool.maxAbundance = std::max(pool.minAbundance,
                        item.value("maxAbundance", 1.2));
                    pool.attribute = item.value("attribute", std::string{"insight"});
                    pool.toolCategory = item.value("toolCategory", std::string{});
                    pool.danger = std::clamp(item.value("danger", 0.0), 0.0, 1.0);
                    pool.minItems = std::max(0, item.value("minItems", 1));
                    pool.maxItems = std::max(pool.minItems, item.value("maxItems", 3));
                    pool.featuredIds = stringArray(item, "featuredIds");
                    pool.excludedIds = stringArray(item, "excludedIds");
                    if (item.contains("weatherWeights") && item.at("weatherWeights").is_object())
                        for (const auto& [key, value] : item.at("weatherWeights").items())
                            if (value.is_number()) pool.weatherWeights[key] = value.get<double>();
                    if (item.contains("seasonWeights") && item.at("seasonWeights").is_object())
                        for (const auto& [key, value] : item.at("seasonWeights").items())
                            if (value.is_number()) pool.seasonWeights[key] = value.get<double>();
                    pool.toolTierMin = std::max(0, item.value("toolTierMin", 0));
                    pool.depletionSensitivity =
                        std::clamp(item.value("depletionSensitivity", 0.0), 0.0, 5.0);
                    pool.regrowDays = std::max(0, item.value("regrowDays", 0));
                    pool.rareFindChance = std::clamp(item.value("rareFindChance", 0.0), 0.0, 1.0);
                    pool.hidden = item.value("hidden", false);
                    pool.minDivineSense = std::max(0, item.value("minDivineSense", 0));
                    gatheringPools_.push_back(std::move(pool));
                }
            }
        }
        {
            json kitsJson;
            if (readOptionalJson(dataDirectory + "/item_kits.json", kitsJson)) {
                if (kitsJson.value("schemaVersion", 0) != 1)
                    throw std::runtime_error("Unsupported schemaVersion in item_kits.json");
                std::set<std::string> kitIds;
                for (const auto& item : kitsJson.at("kits")) {
                    KitDefinition kit;
                    kit.id = item.at("id").get<std::string>();
                    requireUnique(kitIds, kit.id, "item kit");
                    kit.name = item.value("name", kit.id);
                    kit.fixedItemIds = stringArray(item, "fixedItemIds");
                    kit.itemBudgetId = item.value("itemBudgetId", std::string{});
                    kit.poolCount = std::max(0, item.value("poolCount", 0));
                    kit.requireShopEligible = item.value("requireShopEligible", true);
                    itemKits_.push_back(std::move(kit));
                }
            }
        }
        {
            json templatesJson;
            if (readOptionalJson(dataDirectory + "/quest_templates.json", templatesJson)) {
                if (templatesJson.value("schemaVersion", 0) != 1)
                    throw std::runtime_error("Unsupported schemaVersion in quest_templates.json");
                std::set<std::string> ids;
                for (const auto& item : templatesJson.at("templates")) {
                    QuestTemplateDefinition tmpl;
                    tmpl.id = item.at("id").get<std::string>();
                    requireUnique(ids, tmpl.id, "quest template");
                    tmpl.name = item.at("name").get<std::string>();
                    tmpl.description = item.value("description", std::string{});
                    tmpl.objectiveType = item.value("objectiveType", std::string{"gather_item"});
                    tmpl.targetId = item.value("targetId", std::string{});
                    tmpl.requiredCount = std::max(1, item.value("requiredCount", 1));
                    tmpl.requiredRealmTier = std::max(0, item.value("requiredRealmTier", 0));
                    tmpl.requiredFavor = std::max(0, item.value("requiredFavor", 0));
                    tmpl.gold = std::max(0, item.value("gold", 0));
                    tmpl.favor = item.value("favor", 0);
                    tmpl.favorNpcId = item.value("favorNpcId", std::string{});
                    tmpl.kitId = item.value("kitId", std::string{});
                    tmpl.expiresDays = std::max(0, item.value("expiresDays", 7));
                    tmpl.chainNextTemplateId = item.value("chainNextTemplateId", std::string{});
                    tmpl.expiryFavorPenalty = std::max(0, item.value("expiryFavorPenalty", 0));
                    tmpl.minTownTier = std::max(0, item.value("minTownTier", 0));
                    tmpl.maxTownTier = std::max(tmpl.minTownTier, item.value("maxTownTier", 12));
                    tmpl.repeatable = item.value("repeatable", true);
                    questTemplates_.push_back(std::move(tmpl));
                }
            }
            json uniformsJson;
            if (readOptionalJson(dataDirectory + "/uniform_profiles.json", uniformsJson)) {
                if (uniformsJson.value("schemaVersion", 0) != 1)
                    throw std::runtime_error("Unsupported schemaVersion in uniform_profiles.json");
                std::set<std::string> ids;
                for (const auto& item : uniformsJson.at("profiles")) {
                    UniformProfileDefinition profile;
                    profile.id = item.at("id").get<std::string>();
                    requireUnique(ids, profile.id, "uniform profile");
                    profile.name = item.value("name", profile.id);
                    profile.itemBudgetId = item.value("itemBudgetId", std::string{});
                    profile.categories = stringArray(item, "categories");
                    profile.requiredTags = stringArray(item, "requiredTags");
                    profile.excludedIds = stringArray(item, "excludedIds");
                    profile.count = std::max(1, item.value("count", 2));
                    uniformProfiles_.push_back(std::move(profile));
                }
            }
        }
        {
            std::set<std::string> budgetIds;
            for (const auto& budget : itemBudgets_) budgetIds.insert(budget.id);
            std::set<std::string> shopProfileIds;
            for (const auto& profile : shopProfiles_) shopProfileIds.insert(profile.id);
            std::set<std::string> containerProfileIds;
            for (const auto& profile : containerProfiles_) containerProfileIds.insert(profile.id);
            const auto requireBudget = [&](const std::string& id, const std::string& owner) {
                if (!id.empty() && !budgetIds.count(id))
                    throw std::runtime_error(owner + " references unknown item budget: " + id);
            };
            for (const auto& profile : shopProfiles_)
                requireBudget(profile.itemBudgetId, "Shop profile " + profile.id);
            for (const auto& profile : containerProfiles_)
                requireBudget(profile.itemBudgetId, "Container profile " + profile.id);
            for (const auto& kit : itemKits_)
                requireBudget(kit.itemBudgetId, "Item kit " + kit.id);
            for (const auto& profile : uniformProfiles_)
                requireBudget(profile.itemBudgetId, "Uniform profile " + profile.id);
            std::set<std::string> gatheringPoolIds;
            for (const auto& pool : gatheringPools_) gatheringPoolIds.insert(pool.id);
            std::set<std::string> kitIds;
            for (const auto& kit : itemKits_) kitIds.insert(kit.id);
            const auto requireKit = [&](const std::string& id, const std::string& owner) {
                if (!id.empty() && !kitIds.count(id))
                    throw std::runtime_error(owner + " references unknown item kit: " + id);
            };
            for (const auto& table : lootTables_) {
                requireBudget(table.itemBudgetId, "Loot table " + table.id);
                if (!table.containerProfileId.empty() &&
                    !containerProfileIds.count(table.containerProfileId))
                    throw std::runtime_error("Loot table " + table.id +
                        " references unknown container profile: " + table.containerProfileId);
            }
            for (const auto& enemy : enemies_)
                requireBudget(enemy.itemBudgetId, "Enemy " + enemy.id);
            for (const auto& role : populace_.roles)
                requireBudget(role.itemBudgetId, "Populace role " + role.id);
            for (const auto& town : towns_) {
                for (const auto& building : town.buildings) {
                    if (!building.shopProfileId.empty() &&
                        !shopProfileIds.count(building.shopProfileId))
                        throw std::runtime_error("Building " + building.id +
                            " references unknown shop profile: " + building.shopProfileId);
                }
                for (const auto& npc : town.npcs) {
                    requireBudget(npc.itemBudgetId, "Town NPC " + npc.id);
                }
            }
            for (const auto& interior : townInteriors_) {
                for (const auto& room : interior.rooms) {
                    for (const auto& container : room.containers) {
                        if (!container.containerProfileId.empty() &&
                            !containerProfileIds.count(container.containerProfileId))
                            throw std::runtime_error("Container " + container.id +
                                " references unknown container profile: " +
                                container.containerProfileId);
                    }
                }
            }
            for (const auto& background : backgrounds_) {
                for (const auto& kitId : background.startingKitIds)
                    requireKit(kitId, "Background " + background.id);
            }
            for (const auto& organization : organizations_) {
                for (const auto& rank : organization.ranks) {
                    requireKit(rank.stockKitId, "Organization rank " + organization.id +
                        "/" + rank.id);
                    for (const auto& kitId : rank.stockKitIds)
                        requireKit(kitId, "Organization rank " + organization.id + "/" + rank.id);
                    for (const auto& kitId : rank.promotionKitIds)
                        requireKit(kitId, "Organization promotion kit " + organization.id +
                            "/" + rank.id);
                }
            }
            for (const auto& tmpl : questTemplates_)
                requireKit(tmpl.kitId, "Quest template " + tmpl.id);
            for (const auto& quest : quests_)
                requireKit(quest.rewards.kitId, "Quest " + quest.id);
            const auto requireGatherPool = [&](const std::string& poolId,
                                               const std::string& owner) {
                if (!poolId.empty() && !gatheringPoolIds.count(poolId))
                    throw std::runtime_error(owner +
                        " references unknown gathering pool: " + poolId);
            };
            for (const auto& location : locations_)
                for (const auto& poolId : location.gatherPoolIds)
                    requireGatherPool(poolId, "Location " + location.id);
            for (const auto& biome : biomes_)
                for (const auto& poolId : biome.gatherPoolIds)
                    requireGatherPool(poolId, "Biome " + biome.id);
        }
        if (!crafting_.load(dataDirectory, error)) return false;
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool GameDataRegistry::validateItemReferences(const ItemRegistry& items, std::string& error,
                                              const config::BalanceConfig* balance) const {
    try {
        for (const auto& background : backgrounds_) {
            for (const auto& itemId : background.startingItemIds) {
                if (!items.items().contains(itemId))
                    throw std::runtime_error("Unknown starting item for background " + background.id + ": " + itemId);
            }
        }
        for (const auto& crop : farmCrops_) {
            if (!items.items().contains(crop.id))
                throw std::runtime_error("Unknown farm crop item: " + crop.id);
            if (!items.items().contains(crop.seedItemId))
                throw std::runtime_error("Unknown farm seed item: " + crop.seedItemId);
        }
        for (const auto& recipe : recipes_) {
            if (!items.items().contains(recipe.outputItemId))
                throw std::runtime_error("Unknown recipe output item: " + recipe.outputItemId);
            for (const auto& ingredient : recipe.ingredients) {
                if (!ingredient.itemId.empty()) {
                    if (!items.items().contains(ingredient.itemId))
                        throw std::runtime_error("Unknown recipe ingredient: " +
                            ingredient.itemId);
                } else if (systems::IngredientPool::candidateItems(items, ingredient).empty()) {
                    throw std::runtime_error("Recipe ingredient pool resolves no items: " +
                        recipe.id);
                }
            }
        }
        for (const auto& recipe : cookingRecipes_) {
            for (const auto& input : recipe.inputs) {
                if (!input.itemId.empty()) {
                    if (!items.items().contains(input.itemId))
                        throw std::runtime_error("Unknown cooking ingredient: " + input.itemId);
                } else if (systems::IngredientPool::candidateItems(items, input).empty()) {
                    throw std::runtime_error("Cooking ingredient pool resolves no items: " +
                        recipe.id);
                }
            }
        }
        for (const auto& kit : itemKits_) {
            for (const auto& itemId : kit.fixedItemIds)
                if (!items.items().contains(itemId))
                    throw std::runtime_error("Unknown item kit fixed item: " + kit.id +
                        " -> " + itemId);
        }
        for (const auto& pool : gatheringPools_) {
            for (const auto& itemId : pool.featuredIds)
                if (!items.items().contains(itemId))
                    throw std::runtime_error("Unknown gathering pool featured item: " +
                        pool.id + " -> " + itemId);
            for (const auto& itemId : pool.excludedIds)
                if (!items.items().contains(itemId))
                    throw std::runtime_error("Unknown gathering pool excluded item: " +
                        pool.id + " -> " + itemId);
        }
        const std::set<std::string> equipmentSlotIds = {
            "main_hand", "off_hand", "body", "head", "accessory", "trinket",
            "tool_farming", "tool_harvesting", "tool_mining", "tool_woodcutting",
            "tool_forging", "tool_fishing", "tool_light", "tool_butchery",
            "tool_climbing", "back"
        };
        std::set<std::string> knownAttributes;
        for (const auto& attribute : attributes_) knownAttributes.insert(attribute.id);
        std::set<std::string> knownElements;
        for (const auto& element : elements_) knownElements.insert(element.id);
        std::set<std::string> knownAnatomy;
        for (const auto& node : anatomyNodes_) knownAnatomy.insert(node.id);
        std::set<std::string> knownStyles;
        for (const auto& style : combatStyles_) knownStyles.insert(style.id);
        for (const auto& town : towns_) {
            const auto* tier = townTier(town.tierId);
            if (!tier) continue;
            for (const auto& building : town.buildings) {
                for (const auto& itemId : building.stockItemIds) {
                    const auto item = items.items().find(itemId);
                    if (item == items.items().end())
                        throw std::runtime_error("Unknown town stock item: " + itemId);
                    if (std::find(building.acceptedCurrencies.begin(),
                            building.acceptedCurrencies.end(), item->second.currency) ==
                        building.acceptedCurrencies.end())
                        throw std::runtime_error("Town stock item currency is not accepted by shop: " +
                            building.id + " / " + itemId);
                    if (building.marketClass == "public_mortal" &&
                        item->second.currency == core::Currency::SpiritStones)
                        throw std::runtime_error("Public mortal shop stocks spirit-stone goods: " +
                            building.id + " / " + itemId);
                    if (building.marketClass == "public_mortal" &&
                        item->second.tier > tier->commonItemTierCap)
                        throw std::runtime_error("Public mortal shop item exceeds tier cap: " +
                            building.id + " / " + itemId);
                    if (building.marketClass == "private_cultivator" &&
                        item->second.tier > tier->rareItemTierCap)
                        throw std::runtime_error("Private cultivator vendor item exceeds tier cap: " +
                            building.id + " / " + itemId);
                    if (building.marketClass == "cultivator_public" &&
                        item->second.tier > tier->commonItemTierCap &&
                        item->second.tier > tier->rareItemTierCap)
                        throw std::runtime_error("Cultivator shop item exceeds tier cap: " +
                            building.id + " / " + itemId);
                }
                if (!building.mealItemId.empty() && !items.items().contains(building.mealItemId))
                    throw std::runtime_error("Unknown town meal item: " + building.mealItemId);
            }
        }
        for (const auto& quest : quests_) {
            for (const auto& objective : quest.objectives) {
                if (!objective.itemId.empty() && !items.items().contains(objective.itemId))
                    throw std::runtime_error("Quest references unknown item: " + objective.itemId);
            }
            if (!quest.rewards.itemId.empty() && !items.items().contains(quest.rewards.itemId))
                throw std::runtime_error("Quest reward references unknown item: " +
                    quest.rewards.itemId);
        }
        for (const auto& animalEntry : animals_) {
            for (const std::string* itemId : {&animalEntry.meatItemId,
                     &animalEntry.produceItemId, &animalEntry.feedItemId}) {
                if (!itemId->empty() && !items.items().contains(*itemId))
                    throw std::runtime_error("Animal " + animalEntry.id +
                        " references unknown item: " + *itemId);
            }
        }
        for (const auto& recipe : cookingRecipes_) {
            if (!items.items().contains(recipe.outputItemId))
                throw std::runtime_error("Cooking recipe references unknown output item: " +
                    recipe.outputItemId);
            for (const auto& input : recipe.inputs) {
                if (!input.itemId.empty()) {
                    if (!items.items().contains(input.itemId))
                        throw std::runtime_error("Cooking recipe references unknown input item: " +
                            input.itemId);
                } else if (systems::IngredientPool::candidateItems(items, input).empty()) {
                    throw std::runtime_error("Cooking recipe input pool resolves no items: " +
                        recipe.id);
                }
            }
        }
        for (const auto& table : lootTables_) {
            for (const auto& roll : table.rolls) {
                if (!roll.itemId.empty() && !items.items().contains(roll.itemId))
                    throw std::runtime_error("Loot table " + table.id +
                        " references unknown item: " + roll.itemId);
            }
        }
        for (const auto& location : locations_) {
            for (const auto& resource : location.resources) {
                if (!items.items().contains(resource.itemId))
                    throw std::runtime_error("Location " + location.id +
                        " gathers unknown item: " + resource.itemId);
            }
        }
        for (const auto& [itemId, item] : items.items()) {
            (void)itemId;
            if (!item.grantedSkillId.empty() && !technique(item.grantedSkillId))
                throw std::runtime_error("Item references unknown technique: " + item.grantedSkillId);
            if (!item.grantedMethodId.empty() && !method(item.grantedMethodId))
                throw std::runtime_error("Item references unknown method: " + item.grantedMethodId);
            for (const auto& listId : item.knowledgeListIds) {
                if (!crafting_.knowledgeList(listId))
                    throw std::runtime_error("Item references unknown knowledge list: " +
                        item.id + " -> " + listId);
            }
            if (!item.attachedSkillId.empty() && !technique(item.attachedSkillId))
                throw std::runtime_error("Item references unknown attached technique: " +
                    item.attachedSkillId);
            for (const auto& [attributeId, value] : item.attributeRequirements) {
                (void)value;
                requireKnown(knownAttributes, attributeId, "item requirement");
            }
            for (const auto& slot : item.equipmentSlots)
                requireKnown(equipmentSlotIds, slot, "item equipment slot");
            for (const auto& nodeId : item.requiredAnatomy)
                requireKnown(knownAnatomy, nodeId, "item anatomy requirement");
            requireKnown(knownAttributes, item.scalingAttribute, "item scaling attribute");
            requireKnown(knownElements, item.elementId, "item element");
            requireKnown(knownStyles, item.combatStyleId, "item combat style");
            if (!item.weaponProfileId.empty()) {
                const auto* profile = weaponProfile(item.weaponProfileId);
                if (!profile)
                    throw std::runtime_error("Item references unknown weapon profile: " +
                                             item.id + " -> " + item.weaponProfileId);
                if (item.category != "weapon")
                    throw std::runtime_error("Non-weapon item references weapon profile: " + item.id);
                if (!item.combatStyleId.empty() && item.combatStyleId != profile->combatStyleId)
                    throw std::runtime_error("Weapon profile style does not match item style: " +
                                             item.id + " / " + item.weaponProfileId);
            }
            // Every item owns a usable fire profile; transformed results must
            // resolve to a real item after the full catalog is assembled.
            if (item.fireResultItemId.empty() ||
                !items.items().contains(item.fireResultItemId))
                throw std::runtime_error("Item fire profile result is unknown: " +
                    item.id + " -> " + item.fireResultItemId);
            if (item.fireMaterial != "organic" && item.fireMaterial != "metallic")
                throw std::runtime_error("Item fire profile material is invalid: " + item.id);
            if (item.fireLowerMinutes < 0 || item.fireUpperMinutes < item.fireLowerMinutes)
                throw std::runtime_error("Item fire profile thresholds are invalid: " + item.id);
            if (item.qiRecoveryPercent < 0.0)
                throw std::runtime_error("Item Qi recovery is negative: " + item.id);
            double foodXpTotal = 0.0;
            for (const auto& [attributeId, amount] : item.foodXp) {
                requireKnown(knownAttributes, attributeId, "food XP attribute");
                if (amount <= 0.0 || !std::isfinite(amount))
                    throw std::runtime_error("Item food XP amount is invalid: " + item.id);
                foodXpTotal += amount;
            }
            if (item.qiInfused && item.fireResultItemId != item.id &&
                !items.items().at(item.fireResultItemId).qiInfused)
                throw std::runtime_error("Qi-infused item fire result is not Qi-infused: " +
                    item.id);
            if (balance != nullptr &&
                (!item.foodXp.empty() || item.qiRecoveryPercent > 0.0)) {
                const double benefit = item.qiRecoveryPercent +
                    balance->food.xpBenefitWeight * foodXpTotal;
                const std::size_t index = static_cast<std::size_t>(
                    std::clamp(item.tier, 0,
                        static_cast<int>(balance->food.pillBenefitByTier.size()) - 1));
                const double cap = balance->food.maxCookedMeatBenefitOfPill *
                    balance->food.pillBenefitByTier[index];
                if (benefit > cap + 1.0e-9)
                    throw std::runtime_error("Cooked-meat benefit exceeds pill balance cap: " +
                        item.id);
            }
        }
        std::unordered_map<std::string, std::string> itemCategories;
        for (const auto& [itemId, item] : items.items()) itemCategories[itemId] = item.category;
        if (!crafting_.validateItemReferences(itemCategories, error)) return false;
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

const FarmCropDefinition* GameDataRegistry::farmCrop(const std::string& id) const {
    for (const auto& crop : farmCrops_)
        if (crop.id == id) return &crop;
    return nullptr;
}

const ToxinTypeDefinition* GameDataRegistry::toxinType(const std::string& id) const {
    const auto found = std::find_if(toxinTypes_.begin(), toxinTypes_.end(),
        [&id](const ToxinTypeDefinition& def) { return def.id == id; });
    return found == toxinTypes_.end() ? nullptr : &*found;
}

const AnatomyNodeDefinition* GameDataRegistry::anatomyNode(const std::string& id) const {
    const auto found = std::find_if(anatomyNodes_.begin(), anatomyNodes_.end(),
        [&id](const auto& node) { return node.id == id; });
    return found == anatomyNodes_.end() ? nullptr : &*found;
}

const LocationDefinition* GameDataRegistry::location(const std::string& id) const {
    const auto found = std::find_if(locations_.begin(), locations_.end(),
        [&id](const LocationDefinition& entry) { return entry.id == id; });
    return found == locations_.end() ? nullptr : &*found;
}

const BiomeDefinition* GameDataRegistry::biome(const std::string& id) const {
    const auto found = std::find_if(biomes_.begin(), biomes_.end(),
        [&id](const BiomeDefinition& entry) { return entry.id == id; });
    return found == biomes_.end() ? nullptr : &*found;
}

const HazardDefinition* GameDataRegistry::hazard(const std::string& id) const {
    const auto found = std::find_if(hazards_.begin(), hazards_.end(),
        [&id](const HazardDefinition& entry) { return entry.id == id; });
    return found == hazards_.end() ? nullptr : &*found;
}

const EnemyProfileDefinition* GameDataRegistry::enemy(const std::string& id) const {
    const auto found = std::find_if(enemies_.begin(), enemies_.end(),
        [&id](const EnemyProfileDefinition& entry) { return entry.id == id; });
    return found == enemies_.end() ? nullptr : &*found;
}

const LootTableDefinition* GameDataRegistry::lootTable(const std::string& id) const {
    const auto found = std::find_if(lootTables_.begin(), lootTables_.end(),
        [&id](const LootTableDefinition& entry) { return entry.id == id; });
    return found == lootTables_.end() ? nullptr : &*found;
}

const CookingRecipeDefinition* GameDataRegistry::cookingRecipe(const std::string& id) const {
    const auto found = std::find_if(cookingRecipes_.begin(), cookingRecipes_.end(),
        [&id](const CookingRecipeDefinition& entry) { return entry.id == id; });
    return found == cookingRecipes_.end() ? nullptr : &*found;
}

const AnimalDefinition* GameDataRegistry::animal(const std::string& id) const {
    const auto found = std::find_if(animals_.begin(), animals_.end(),
        [&id](const AnimalDefinition& entry) { return entry.id == id; });
    return found == animals_.end() ? nullptr : &*found;
}

const HiddenSiteTemplateDefinition* GameDataRegistry::hiddenSite(const std::string& id) const {
    const auto found = std::find_if(hiddenSites_.begin(), hiddenSites_.end(),
        [&id](const HiddenSiteTemplateDefinition& entry) { return entry.id == id; });
    return found == hiddenSites_.end() ? nullptr : &*found;
}

const ItemBudgetDefinition* GameDataRegistry::itemBudget(const std::string& id) const {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(itemBudgets_.begin(), itemBudgets_.end(),
        [&id](const ItemBudgetDefinition& entry) { return entry.id == id; });
    return found == itemBudgets_.end() ? nullptr : &*found;
}

const ShopProfileDefinition* GameDataRegistry::shopProfile(const std::string& id) const {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(shopProfiles_.begin(), shopProfiles_.end(),
        [&id](const ShopProfileDefinition& entry) { return entry.id == id; });
    return found == shopProfiles_.end() ? nullptr : &*found;
}

const ContainerProfileDefinition* GameDataRegistry::containerProfile(
        const std::string& id) const {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(containerProfiles_.begin(), containerProfiles_.end(),
        [&id](const ContainerProfileDefinition& entry) { return entry.id == id; });
    return found == containerProfiles_.end() ? nullptr : &*found;
}

const GatheringPoolDefinition* GameDataRegistry::gatheringPool(
        const std::string& id) const {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(gatheringPools_.begin(), gatheringPools_.end(),
        [&id](const GatheringPoolDefinition& entry) { return entry.id == id; });
    return found == gatheringPools_.end() ? nullptr : &*found;
}

const KitDefinition* GameDataRegistry::itemKit(const std::string& id) const {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(itemKits_.begin(), itemKits_.end(),
        [&id](const KitDefinition& entry) { return entry.id == id; });
    return found == itemKits_.end() ? nullptr : &*found;
}

const QuestTemplateDefinition* GameDataRegistry::questTemplate(const std::string& id) const {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(questTemplates_.begin(), questTemplates_.end(),
        [&id](const QuestTemplateDefinition& entry) { return entry.id == id; });
    return found == questTemplates_.end() ? nullptr : &*found;
}

const UniformProfileDefinition* GameDataRegistry::uniformProfile(
        const std::string& id) const {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(uniformProfiles_.begin(), uniformProfiles_.end(),
        [&id](const UniformProfileDefinition& entry) { return entry.id == id; });
    return found == uniformProfiles_.end() ? nullptr : &*found;
}

const QuestDefinition* GameDataRegistry::quest(const std::string& id) const {
    const auto found = std::find_if(quests_.begin(), quests_.end(),
        [&id](const QuestDefinition& entry) { return entry.id == id; });
    return found == quests_.end() ? nullptr : &*found;
}

const PropertyDefinition* GameDataRegistry::property(const std::string& id) const {
    const auto found = std::find_if(properties_.begin(), properties_.end(),
        [&id](const PropertyDefinition& entry) { return entry.id == id; });
    return found == properties_.end() ? nullptr : &*found;
}

const FacilityDefinition* GameDataRegistry::facility(const std::string& id) const {
    const auto found = std::find_if(facilities_.begin(), facilities_.end(),
        [&id](const FacilityDefinition& entry) { return entry.id == id; });
    return found == facilities_.end() ? nullptr : &*found;
}

const MethodDefinition* GameDataRegistry::method(const std::string& id) const {
    const auto found = std::find_if(methods_.begin(), methods_.end(),
        [&id](const auto& method) { return method.id == id; });
    return found == methods_.end() ? nullptr : &*found;
}

const TechniqueDefinition* GameDataRegistry::technique(const std::string& id) const {
    const auto found = std::find_if(techniques_.begin(), techniques_.end(),
        [&id](const auto& technique) { return technique.id == id; });
    return found == techniques_.end() ? nullptr : &*found;
}

const CombatStyleDefinition* GameDataRegistry::combatStyle(const std::string& id) const {
    const auto found = std::find_if(combatStyles_.begin(), combatStyles_.end(),
        [&id](const auto& style) { return style.id == id; });
    return found == combatStyles_.end() ? nullptr : &*found;
}

const WeaponProfileDefinition* GameDataRegistry::weaponProfile(const std::string& id) const {
    const auto found = std::find_if(weaponProfiles_.begin(), weaponProfiles_.end(),
        [&id](const auto& profile) { return profile.id == id; });
    return found == weaponProfiles_.end() ? nullptr : &*found;
}

const TownTierDefinition* GameDataRegistry::townTier(const std::string& id) const {
    const auto found = std::find_if(townTiers_.begin(), townTiers_.end(),
        [&id](const auto& tier) { return tier.id == id; });
    return found == townTiers_.end() ? nullptr : &*found;
}

const TownInteriorDefinition* GameDataRegistry::interior(const std::string& id) const {
    const auto found = std::find_if(townInteriors_.begin(), townInteriors_.end(),
        [&id](const auto& interior) { return interior.id == id; });
    return found == townInteriors_.end() ? nullptr : &*found;
}

const GradeDefinition* GameDataRegistry::grade(const std::string& id) const {
    const auto found = std::find_if(grades_.begin(), grades_.end(),
        [&id](const auto& grade) { return grade.id == id; });
    return found == grades_.end() ? nullptr : &*found;
}

const RaceDefinition* GameDataRegistry::race(const std::string& id) const {
    const auto found = std::find_if(races_.begin(), races_.end(),
        [&id](const auto& race) { return race.id == id; });
    return found == races_.end() ? nullptr : &*found;
}

const ElementDefinition* GameDataRegistry::element(const std::string& id) const {
    const auto found = std::find_if(elements_.begin(), elements_.end(),
        [&id](const auto& element) { return element.id == id; });
    return found == elements_.end() ? nullptr : &*found;
}

int GameDataRegistry::gradeRank(const std::string& id) const {
    for (std::size_t i = 0; i < grades_.size(); ++i) if (grades_[i].id == id) return static_cast<int>(i);
    return -1;
}

} // namespace terra::registry
