#include "ItemRegistry.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <random>
#include <stdexcept>

namespace terra::registry {
namespace {

using json = nlohmann::json;

std::uint64_t hashString(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char ch : text) {
        hash ^= ch;
        hash *= 1099511628211ull;
    }
    return hash;
}

std::string slugify(const std::string& text) {
    std::string slug;
    for (char ch : text) {
        const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9')) {
            slug += lower;
        } else if (!slug.empty() && slug.back() != '_') {
            slug += '_';
        }
    }
    while (!slug.empty() && slug.back() == '_') slug.pop_back();
    return slug;
}

double rollRange(std::mt19937_64& rng, const json& node, double fallbackMin, double fallbackMax) {
    if (node.is_array() && node.size() == 2)
        return std::uniform_real_distribution<double>(
            node[0].get<double>(), node[1].get<double>())(rng);
    if (node.is_number()) return node.get<double>();
    return std::uniform_real_distribution<double>(fallbackMin, fallbackMax)(rng);
}

const char* rarityForTier(int tier) {
    switch (tier) {
    case 0: return "common";
    case 1: return "uncommon";
    case 2: return "rare";
    case 3: return "epic";
    default: return "legendary";
    }
}

void applyDefaultFireProfile(terra::core::ItemDefinition& item) {
    const bool metallic = item.category == "weapon" || item.category == "armor" ||
        item.category == "tool" || item.category == "cauldron";
    item.fireMaterial = metallic ? "metallic" : "organic";
    item.qiInfused = item.qiInfused || item.magical || !item.elementId.empty() ||
        item.tier >= 1;
    item.fireResultItemId = item.id;
    item.fireLowerMinutes = 0;
    item.fireUpperMinutes = 60 + std::max(0, item.tier) * 30;
}

terra::core::ItemDefinition parseItem(const json& entry) {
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
    item.ailmentCureTag = entry.value("ailmentCureTag", std::string{});
    item.runeQiCostReduction = entry.value("runeQiCostReduction", 0.0);
    item.runeSpeedBonus = entry.value("runeSpeedBonus", 0.0);
    item.magical = entry.value("magical", false);
    if (entry.contains("armorCoverage")) {
        if (!entry.at("armorCoverage").is_object())
            throw std::runtime_error("armorCoverage must be an object: " +
                entry.value("id", std::string{}));
        for (const auto& [nodeId, weight] : entry.at("armorCoverage").items()) {
            const double value = weight.get<double>();
            if (!std::isfinite(value) || value < 0.0 || value > 1.0)
                throw std::runtime_error("Invalid armorCoverage weight: " +
                    entry.value("id", std::string{}) + "/" + nodeId);
            item.armorCoverage[nodeId] = value;
        }
    }
    item.meridianQualityGain = entry.value("meridianQuality", 0.0);
    item.organic = entry.value("organic", false);
    const auto readAmountMap = [&entry, &item](const char* key,
        std::unordered_map<std::string, double>& out) {
        if (!entry.contains(key) || !entry.at(key).is_object()) return;
        for (const auto& [name, value] : entry.at(key).items()) {
            const double amount = value.get<double>();
            if (!std::isfinite(amount) || amount < 0.0)
                throw std::runtime_error(std::string{"Invalid "} + key + " amount: " + item.id);
            out[name] = amount;
        }
    };
    readAmountMap("toxins", item.toxins);
    readAmountMap("toxinCures", item.toxinCures);
    readAmountMap("attributeGain", item.attributeGain);
    if (entry.contains("pillEffects") && entry.at("pillEffects").is_object()) {
        const auto& pill = entry.at("pillEffects");
        item.qiRestorePercent = std::max(0.0, pill.value("qiRestorePercent", 0.0));
        item.qiRestoreFlat = std::max(0.0, pill.value("qiRestoreFlat", 0.0));
        item.cultivationBuffMultiplier = pill.value("cultivationBuffMultiplier", 1.0);
        item.cultivationBuffHours = std::max(0.0, pill.value("cultivationBuffHours", 0.0));
        item.baseMaximumQiGain = std::max(0.0, pill.value("baseMaximumQiGain", 0.0));
        item.bloodRestorePercent = std::max(0.0, pill.value("bloodRestorePercent", 0.0));
        item.bloodRestoreFlat = std::max(0.0, pill.value("bloodRestoreFlat", 0.0));
        item.bodyTemperingGain = std::max(0.0, pill.value("bodyTemperingGain", 0.0));
        item.bloodTemperingGain = std::max(0.0, pill.value("bloodTemperingGain", 0.0));
    }
    item.bleedChance = entry.value("bleedChance", 0.0);
    item.bleedAmount = entry.value("bleedAmount", 0.0);
    item.bloodSpellPower = entry.value("bloodSpellPower", 0.0);
    item.elementId = entry.value("elementId", std::string{});
    item.combatStyleId = entry.value("combatStyleId", std::string{});
    item.weaponProfileId = entry.value("weaponProfileId", std::string{});
    item.physicalDamage = entry.value("physicalDamage", 0.0);
    item.soulDamage = entry.value("soulDamage", 0.0);
    item.physicalReductionPercent = entry.value("physicalReductionPercent", 0.0);
    item.soulReductionPercent = entry.value("soulReductionPercent", 0.0);
    item.absorptionCap = entry.value("absorptionCap", 0.0);
    item.maximumDurability = entry.value("maximumDurability", 100);
    item.hungerReduction = entry.value("hungerReduction", 0.0);
    item.qiInfused = entry.value("qiInfused", false);
    if (entry.contains("foodEffects") && entry.at("foodEffects").is_object()) {
        const auto& food = entry.at("foodEffects");
        item.qiRecoveryPercent = std::max(0.0, food.value("qiRecoveryPercent", 0.0));
        if (food.contains("xp") && food.at("xp").is_object()) {
            for (const auto& [attributeId, value] : food.at("xp").items()) {
                const double amount = value.get<double>();
                if (amount > 0.0) item.foodXp[attributeId] = amount;
            }
        }
        item.qiInfused = item.qiInfused || item.qiRecoveryPercent > 0.0;
    }
    if (entry.contains("fire") && entry.at("fire").is_object()) {
        const auto& fire = entry.at("fire");
        item.fireResultItemId = fire.value("result", std::string{});
        item.fireLowerMinutes = std::max(0, fire.value("lowerMinutes", 0));
        item.fireUpperMinutes = std::max(item.fireLowerMinutes,
            fire.value("upperMinutes", item.fireLowerMinutes));
        item.fireMaterial = fire.value("material", std::string{"organic"});
    }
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
    item.unique = entry.value("unique", false);
    item.shopEligible = entry.value("shopEligible", !item.unique);
    item.powerClassOverride = entry.value("powerClassOverride", std::string{});
    item.powerBandOverride = entry.value("powerBandOverride", std::string{});
    if (!item.powerBandOverride.empty() && item.powerBandOverride != "bad" &&
        item.powerBandOverride != "common" && item.powerBandOverride != "rare" &&
        item.powerBandOverride != "legendary")
        throw std::runtime_error("Invalid powerBandOverride: " + item.id);
    if (entry.contains("schematicIds"))
        item.schematicIds = entry.at("schematicIds").get<std::vector<std::string>>();
    if (entry.contains("effectTags"))
        item.effectTags = entry.at("effectTags").get<std::vector<std::string>>();
    if (entry.contains("ingredientTags"))
        item.ingredientTags = entry.at("ingredientTags").get<std::vector<std::string>>();
    if (entry.contains("baseProperties"))
        item.baseProperties = entry.at("baseProperties").get<std::unordered_map<std::string, double>>();
    if (item.id.empty() || item.name.empty() || item.stackLimit <= 0 || item.weight < 0.0 || item.value < 0 ||
        item.breakthroughDifficultyReduction < 0.0 || item.physicalDamage < 0.0 ||
        item.soulDamage < 0.0 || item.physicalReductionPercent < 0.0 ||
        item.soulReductionPercent < 0.0 || item.absorptionCap < 0.0 ||
        item.maximumDurability <= 0 || item.hungerReduction < 0.0 ||
        item.runeSlots < 0 || item.scalingPerPoint < 0.0 ||
        item.toolPower < 0.0 || item.toolWearPerHour < 0 ||
        item.qiRecoveryPercent < 0.0 || item.fireLowerMinutes < 0 ||
        item.fireUpperMinutes < item.fireLowerMinutes ||
        (item.fireMaterial != "organic" && item.fireMaterial != "metallic") ||
        !std::isfinite(item.meridianQualityGain) || item.meridianQualityGain < 0.0)
        throw std::runtime_error("Invalid item definition: " + item.id);
    if (!entry.contains("fire")) applyDefaultFireProfile(item);
    if (entry.contains("stats")) item.stats = entry.at("stats").get<std::unordered_map<std::string, double>>();
    if (const auto found = item.stats.find("meridianQuality");
        found != item.stats.end() && item.meridianQualityGain <= 0.0)
        item.meridianQualityGain = std::max(0.0, found->second);
    return item;
}

void expandTemplates(const json& root,
                     std::unordered_map<std::string, terra::core::ItemDefinition>& catalog) {
    const std::uint64_t catalogSeed = static_cast<std::uint64_t>(
        root.value("catalogSeed", 1));
    for (const auto& tmpl : root.at("templates")) {
        terra::core::ItemDefinition base;
        base.generated = true;
        base.templateId = tmpl.at("id").get<std::string>();
        base.category = tmpl.at("category").get<std::string>();
        base.combatStyleId = tmpl.value("combatStyleId", std::string{});
        base.weaponProfileId = tmpl.value("weaponProfileId", std::string{});
        base.toolCategory = tmpl.value("toolCategory", std::string{});
        base.scalingAttribute = tmpl.value("scalingAttribute", std::string{});
        base.scalingPerPoint = tmpl.value("scalingPerPoint", 0.0);
        if (tmpl.contains("equipmentSlots"))
            base.equipmentSlots = tmpl.at("equipmentSlots").get<std::vector<std::string>>();
        const std::vector<std::string> patterns =
            tmpl.value("namePatterns", std::vector<std::string>{"{theme} Item"});
        for (const auto& theme : tmpl.at("themes")) {
            const std::string themeName = theme.at("name").get<std::string>();
            const std::string themeSlug = slugify(themeName);
            const std::string elementId = theme.value("elementId", std::string{});
            for (const auto& tierSpec : tmpl.at("tiers")) {
                const int tier = tierSpec.value("tier", 0);
                const int variants = std::max(1, tierSpec.value("variantsPerTheme", 1));
                for (int variant = 1; variant <= variants; ++variant) {
                    terra::core::ItemDefinition item = base;
                    const std::string seedKey = base.templateId + "|" + themeSlug + "|" +
                        std::to_string(tier) + "|" + std::to_string(variant);
                    std::mt19937_64 rng(catalogSeed ^ hashString(seedKey));
                    item.id = "gen_" + base.templateId + "_t" + std::to_string(tier) + "_" +
                        themeSlug + "_" + std::to_string(variant);
                    if (catalog.contains(item.id)) continue; // authored wins
                    std::string pattern = patterns[static_cast<std::size_t>(
                        variant - 1) % patterns.size()];
                    const std::string marker = "{theme}";
                    if (const std::size_t pos = pattern.find(marker); pos != std::string::npos)
                        pattern.replace(pos, marker.size(), themeName);
                    item.name = pattern;
                    item.description = "A tier-" + std::to_string(tier) + " " + item.category +
                        " shaped by the " + base.templateId + " pattern.";
                    item.tier = tier;
                    item.rarity = rarityForTier(tier);
                    item.elementId = elementId;
                    item.weight = tierSpec.value("weight", 1.0);
                    item.value = static_cast<int>(std::ceil(rollRange(rng,
                        tierSpec.value("value", json::array({10, 20})), 10.0, 20.0)));
                    item.currency = terra::core::currencyFromId(
                        tierSpec.value("currency", std::string{"gold"}));
                    item.maximumDurability = tierSpec.value("maximumDurability",
                        tierSpec.value("durability", 100));
                    if (tierSpec.contains("stackLimit"))
                        item.stackLimit = tierSpec.value("stackLimit", 1);
                    else if (item.category == "pill" || item.category == "food")
                        item.stackLimit = 20;
                    else if (item.category == "treasure")
                        item.stackLimit = 5;
                    else
                        item.stackLimit = 1;
                    if (tierSpec.contains("damage")) {
                        item.physicalDamage = rollRange(rng, tierSpec.at("damage"), 1.0, 5.0);
                        item.stats["physicalDamage"] = item.physicalDamage;
                    }
                    if (tierSpec.contains("reduction")) {
                        const double reduction =
                            rollRange(rng, tierSpec.at("reduction"), 2.0, 6.0);
                        item.physicalReductionPercent = reduction / 100.0;
                        item.soulReductionPercent = reduction * 0.6 / 100.0;
                        item.absorptionCap = rollRange(rng,
                            tierSpec.value("absorption", json::array({2.0, 5.0})), 2.0, 5.0);
                    }
                    if (tierSpec.contains("toolPower")) {
                        item.toolPower = rollRange(rng, tierSpec.at("toolPower"), 1.0, 1.5);
                        item.toolWearPerHour = tier == 0 ? 2 : 1;
                    }
                    if (tierSpec.contains("hunger"))
                        item.hungerReduction = rollRange(rng, tierSpec.at("hunger"), 10.0, 20.0);
                    if (tierSpec.contains("breakthrough"))
                        item.breakthroughDifficultyReduction =
                            rollRange(rng, tierSpec.at("breakthrough"), 1.0, 3.0);
                    if (tierSpec.contains("statRanges")) {
                        for (const auto& [key, range] : tierSpec.at("statRanges").items())
                            item.stats[key] = rollRange(rng, range, 1.0, 5.0);
                    }
                    if (tierSpec.contains("runeSlots"))
                        item.runeSlots = tierSpec.value("runeSlots", 0);
                    else if (item.category == "weapon" || item.category == "armor")
                        item.runeSlots = tier >= 2 ? 1 : 0;
                    if (tmpl.contains("attachedSkillId") &&
                        tier >= tmpl.value("attachedFromTier", 0))
                        item.attachedSkillId = tmpl.value("attachedSkillId", std::string{});
                    if (!tmpl.contains("fire") || !tmpl.at("fire").is_object())
                        applyDefaultFireProfile(item);
                    // Organic template items derive a typed toxin profile
                    // (v56): every organic item resolves to a type+amount.
                    if (item.toxins.empty() &&
                        (item.category == "food" || item.category == "material" ||
                         item.category == "ingredient" || item.category == "pill")) {
                        item.organic = true;
                        const std::string& toxinType =
                            item.category == "food" ? "rot" : "plant";
                        item.toxins[toxinType] = 0.05 + 0.02 * std::max(0, tier);
                    }
                    catalog.emplace(item.id, std::move(item));
                }
            }
        }
    }
}

} // namespace

bool ItemRegistry::load(const std::string& path, std::string& error) {
    try {
        std::ifstream input(path);
        if (!input) throw std::runtime_error("Unable to open item bank: " + path);
        json root;
        input >> root;
        if (root.value("schemaVersion", 0) != 1) throw std::runtime_error("Unsupported item bank schemaVersion");
        std::unordered_map<std::string, terra::core::ItemDefinition> loaded;
        for (const auto& entry : root.at("items")) {
            auto item = parseItem(entry);
            if (!loaded.emplace(item.id, std::move(item)).second)
                throw std::runtime_error("Duplicate item id: " + entry.at("id").get<std::string>());
        }
        if (loaded.empty()) throw std::runtime_error("Item bank is empty");
        items_ = std::move(loaded);
        catalogVersion_ = 1;
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool ItemRegistry::loadCatalog(const std::string& itemsDirectory, const std::string& templatesPath,
                               std::string& error) {
    try {
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(itemsDirectory)) {
            if (entry.path().extension() == ".json") files.push_back(entry.path());
        }
        std::sort(files.begin(), files.end());
        if (files.empty()) throw std::runtime_error("Item directory is empty: " + itemsDirectory);
        std::unordered_map<std::string, terra::core::ItemDefinition> loaded;
        for (const auto& file : files) {
            std::ifstream input(file);
            if (!input) throw std::runtime_error("Unable to open item file: " + file.string());
            json root;
            input >> root;
            if (root.value("schemaVersion", 0) != 1)
                throw std::runtime_error("Unsupported item schemaVersion in " + file.string());
            for (const auto& entry : root.at("items")) {
                auto item = parseItem(entry);
                const std::string id = item.id;
                if (!loaded.emplace(id, std::move(item)).second)
                    throw std::runtime_error("Duplicate item id: " + id);
            }
        }
        std::ifstream templatesInput(templatesPath);
        if (!templatesInput)
            throw std::runtime_error("Unable to open item templates: " + templatesPath);
        json templatesRoot;
        templatesInput >> templatesRoot;
        if (templatesRoot.value("schemaVersion", 0) != 1)
            throw std::runtime_error("Unsupported item templates schemaVersion");
        catalogVersion_ = templatesRoot.value("catalogVersion", 1);
        expandTemplates(templatesRoot, loaded);
        if (loaded.empty()) throw std::runtime_error("Item catalog is empty");
        items_ = std::move(loaded);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

} // namespace terra::registry
