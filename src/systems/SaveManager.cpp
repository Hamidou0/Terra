#include "SaveManager.h"

#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace terra::systems {
namespace {
using json = nlohmann::json;

const char* farmStageId(core::FarmStage stage) {
    switch (stage) {
    case core::FarmStage::Untilled: return "untilled";
    case core::FarmStage::Tilled: return "tilled";
    case core::FarmStage::Seeded: return "seeded";
    case core::FarmStage::Sprout: return "sprout";
    case core::FarmStage::Growing: return "growing";
    case core::FarmStage::Ripening: return "ripening";
    case core::FarmStage::Ready: return "ready";
    case core::FarmStage::Stubble: return "stubble";
    case core::FarmStage::Dead: return "dead";
    }
    return "untilled";
}

core::FarmStage farmStageFromId(const std::string& id) {
    if (id == "tilled") return core::FarmStage::Tilled;
    if (id == "seeded") return core::FarmStage::Seeded;
    if (id == "sprout") return core::FarmStage::Sprout;
    if (id == "growing") return core::FarmStage::Growing;
    if (id == "ripening") return core::FarmStage::Ripening;
    if (id == "ready") return core::FarmStage::Ready;
    if (id == "stubble") return core::FarmStage::Stubble;
    if (id == "dead") return core::FarmStage::Dead;
    return core::FarmStage::Untilled;
}

json farmCellToJson(const core::FarmCellState& cell) {
    return {{"stage", farmStageId(cell.stage)},
        {"crop", cell.cropItemId}, {"seed", cell.seedItemId},
        {"plantedDay", cell.plantedDay},
        {"lastWateredDay", cell.lastWateredDay},
        {"lastTendedDay", cell.lastTendedDay},
        {"growth", cell.growth}, {"fertility", cell.fertility},
        {"moisture", cell.moisture}, {"weeds", cell.weeds},
        {"pests", cell.pests}, {"tendCount", cell.tendCount},
        {"neglectDays", cell.neglectDays}};
}

core::FarmCellState farmCellFromJson(const json& value) {
    core::FarmCellState cell;
    cell.stage = farmStageFromId(value.value("stage", std::string{"untilled"}));
    cell.cropItemId = value.value("crop", std::string{});
    cell.seedItemId = value.value("seed", std::string{});
    cell.plantedDay = value.value("plantedDay", 0LL);
    cell.lastWateredDay = value.value("lastWateredDay", -1LL);
    cell.lastTendedDay = value.value("lastTendedDay", -1LL);
    cell.growth = std::clamp(value.value("growth", 0.0), 0.0, 1.0);
    cell.fertility = std::clamp(value.value("fertility", 55.0), 0.0, 100.0);
    cell.moisture = std::clamp(value.value("moisture", 50.0), 0.0, 100.0);
    cell.weeds = std::clamp(value.value("weeds", 0.0), 0.0, 100.0);
    cell.pests = std::clamp(value.value("pests", 0.0), 0.0, 100.0);
    cell.tendCount = std::max(0, value.value("tendCount", 0));
    cell.neglectDays = std::max(0, value.value("neglectDays", 0));
    return cell;
}

json toJson(const core::ActivityState& activity) {
    return {{"active", activity.active}, {"kind", core::activityKindId(activity.kind)},
            {"targetId", activity.targetId}, {"totalHours", activity.totalHours},
            {"completedHours", activity.completedHours},
            {"locationId", activity.locationId}, {"buildingId", activity.buildingId},
            {"actorId", activity.actorId}, {"trainingCap", activity.trainingCap},
            {"trainingCurrency", core::currencyId(activity.trainingCurrency)},
            {"trainingCostPerHour", activity.trainingCostPerHour},
            {"trainingXpMultiplier", activity.trainingXpMultiplier},
            {"workBased", activity.workBased},
            {"requiredWork", activity.requiredWork},
            {"completedWork", activity.completedWork},
            {"lastWorkEfficiency", activity.lastWorkEfficiency},
            {"contractShift", activity.contractShift},
            {"contractJobId", activity.contractJobId},
            {"contractSalary", activity.contractSalary},
            {"contractPaid", activity.contractPaid},
            {"sleepRecoveryMultiplier", activity.sleepRecoveryMultiplier},
            {"completionPaid", activity.completionPaid},
            {"goldPaidThisRun", activity.goldPaidThisRun},
            {"spiritStonesPaidThisRun", activity.spiritStonesPaidThisRun},
            {"goldAccumulator", activity.goldAccumulator},
            {"spiritStoneAccumulator", activity.spiritStoneAccumulator},
            {"payMultiplier", activity.payMultiplier},
            {"gatherAccumulator", activity.gatherAccumulator},
            {"gatherDepletionFactor", activity.gatherDepletionFactor},
            {"gatherYieldMultiplier", activity.gatherYieldMultiplier},
            {"fractionalHours", activity.fractionalHours},
            {"hiveLevel", activity.hiveLevel},
            {"lastMessage", activity.lastMessage}};
}

core::ActivityState activityFromJson(const json& source) {
    core::ActivityState activity;
    activity.active = source.value("active", false);
    activity.kind = core::activityKindFromId(source.value("kind", std::string{"none"}));
    activity.targetId = source.value("targetId", std::string{});
    activity.totalHours = std::max(0, source.value("totalHours", 0));
    activity.completedHours = std::max(0, source.value("completedHours", 0));
    activity.locationId = source.value("locationId", std::string{});
    activity.buildingId = source.value("buildingId", std::string{});
    activity.actorId = source.value("actorId", std::string{});
    activity.trainingCap = std::max(0, source.value("trainingCap", 0));
    activity.trainingCurrency = core::currencyFromId(
        source.value("trainingCurrency", std::string{"gold"}));
    activity.trainingCostPerHour = std::max(0, source.value("trainingCostPerHour", 0));
    activity.trainingXpMultiplier = std::clamp(
        source.value("trainingXpMultiplier", 1.0), 0.0, 5.0);
    activity.workBased = source.value("workBased", false);
    activity.requiredWork = std::max(0.0, source.value("requiredWork", 0.0));
    activity.completedWork = std::max(0.0, source.value("completedWork", 0.0));
    activity.lastWorkEfficiency = std::max(0.01, source.value("lastWorkEfficiency", 1.0));
    activity.contractShift = source.value("contractShift", false);
    activity.contractJobId = source.value("contractJobId", std::string{});
    activity.contractSalary = source.value("contractSalary", 0);
    activity.contractPaid = source.value("contractPaid", false);
    activity.sleepRecoveryMultiplier = std::clamp(
        source.value("sleepRecoveryMultiplier", 1.0), 0.0, 2.0);
    activity.completionPaid = source.value("completionPaid", false);
    activity.goldPaidThisRun = std::max(0, source.value("goldPaidThisRun", 0));
    activity.spiritStonesPaidThisRun = std::max(0,
        source.value("spiritStonesPaidThisRun", 0));
    activity.goldAccumulator = std::max(0.0, source.value("goldAccumulator", 0.0));
    activity.spiritStoneAccumulator = std::max(0.0,
        source.value("spiritStoneAccumulator", 0.0));
    activity.payMultiplier = std::clamp(source.value("payMultiplier", 1.0), 0.05, 5.0);
    activity.gatherAccumulator = std::max(0.0, source.value("gatherAccumulator", 0.0));
    activity.gatherDepletionFactor =
        std::clamp(source.value("gatherDepletionFactor", 1.0), 0.0, 1.0);
    activity.gatherYieldMultiplier =
        std::clamp(source.value("gatherYieldMultiplier", 1.0), 0.0, 4.0);
    activity.fractionalHours =
        std::clamp(source.value("fractionalHours", 0.0), 0.0, 1.0);
    activity.hiveLevel = std::clamp(source.value("hiveLevel", 1), 1, 5);
    activity.lastMessage = source.value("lastMessage", std::string{});
    const bool finished = activity.workBased
        ? activity.completedWork >= activity.requiredWork
        : activity.completedHours >= activity.totalHours;
    if (finished) activity.active = false;
    return activity;
}

void ensureObject(json& parent, const char* key) {
    if (!parent.contains(key) || !parent.at(key).is_object()) parent[key] = json::object();
}

void ensureArray(json& parent, const char* key) {
    if (!parent.contains(key) || !parent.at(key).is_array()) parent[key] = json::array();
}

void migrateV1ToV2(json& root) {
    // Version 1 tolerated missing optional fields. Version 2 makes the clock,
    // Master Mode flag, character containers, and cultivation anchor explicit
    // so later migrations can rely on them.
    if (!root.contains("worldTemplateId") || !root.at("worldTemplateId").is_string())
        root["worldTemplateId"] = "frontier";
    if (!root.contains("hasCharacter") || !root.at("hasCharacter").is_boolean())
        root["hasCharacter"] = false;
    if (!root.contains("masterMode") || !root.at("masterMode").is_boolean())
        root["masterMode"] = false;
    if (!root.contains("verboseCombatLog") || !root.at("verboseCombatLog").is_boolean())
        root["verboseCombatLog"] = false;
    if (!root.contains("hoursIntoDay") || !root.at("hoursIntoDay").is_number())
        root["hoursIntoDay"] = 0.0;
    ensureObject(root, "activity");
    ensureObject(root, "townStock");
    ensureObject(root, "townAssortments");
    if (!root.contains("currentTownId") || !root.at("currentTownId").is_string())
        root["currentTownId"] = "green_river_town";
    if (!root.contains("townLastRestockDay") || !root.at("townLastRestockDay").is_number_integer())
        root["townLastRestockDay"] = 0;
    ensureObject(root, "world");
    if (!root.at("world").contains("day") || !root.at("world").at("day").is_number())
        root["world"]["day"] = 0;
    ensureArray(root.at("world"), "npcs");

    ensureObject(root, "character");
    auto& character = root.at("character");
    ensureObject(character, "attributes");
    ensureArray(character, "learnedCombatSkills");
    ensureObject(character, "techniqueMastery");
    ensureArray(character, "injuries");
    ensureObject(character, "needs");
    ensureArray(character, "rememberedKnowledge");
    if (!character.contains("spiritStones") || !character.at("spiritStones").is_number_integer())
        character["spiritStones"] = 0;
    if (!character.contains("goldCoins") || !character.at("goldCoins").is_number_integer())
        character["goldCoins"] = 0;
    ensureObject(character, "cultivation");
    auto& cultivation = character.at("cultivation");
    if (!cultivation.contains("realmId") || !cultivation.at("realmId").is_string())
        cultivation["realmId"] = "mortal_body_tempering";
    if (!cultivation.contains("realmStage") || !cultivation.at("realmStage").is_number_integer())
        cultivation["realmStage"] = 0;
    for (const char* key : {"currentQi", "maximumQi", "qiExperience", "qiRecoveryPerDay",
                            "breakthroughProgress", "lastBreakthroughQiCost", "breakthroughDifficulty",
                            "pendingBreakthroughReduction"}) {
        if (!cultivation.contains(key) || !cultivation.at(key).is_number())
            cultivation[key] = key == std::string("maximumQi") ? 1.0 : 0.0;
    }
    ensureArray(cultivation, "methods");
}

void migrateV2ToV3(json& root) {
    // Version 3 adds dynamic crafting knowledge, generated item instances, and
    // paused batches. Old saves receive safe empty containers.
    ensureObject(root, "crafting");
    auto& crafting = root.at("crafting");
    ensureObject(crafting, "knowledge");
    ensureObject(crafting, "checkpointKnowledge");
    ensureArray(crafting, "craftedItems");
    ensureArray(crafting, "pausedBatches");
    if (!crafting.contains("nextInstanceNumber") ||
        !crafting.at("nextInstanceNumber").is_number_integer())
        crafting["nextInstanceNumber"] = 1;
    if (root.contains("character")) {
        auto& character = root.at("character");
        if (character.contains("inventory") && character.at("inventory").contains("stacks")) {
            for (auto& stack : character.at("inventory").at("stacks")) {
                if (!stack.contains("instanceId")) stack["instanceId"] = "";
            }
        }
    }
}

void migrateV3ToV4(json& root) {
    // Version 4 adds combat-style progression, activity origins, and trainer
    // metadata. Old saves receive empty or inferred defaults.
    if (root.contains("character")) {
        auto& character = root.at("character");
        ensureObject(character, "combatStyles");
        ensureObject(character, "techniqueMastery");
        ensureArray(character, "learnedCombatSkills");
    }
    if (root.contains("activity")) {
        auto& activity = root.at("activity");
        for (const char* key : {"locationId", "buildingId", "actorId"}) {
            if (!activity.contains(key) || !activity.at(key).is_string())
                activity[key] = "";
        }
        if (!activity.contains("trainingCap") || !activity.at("trainingCap").is_number_integer())
            activity["trainingCap"] = 0;
    }
    if (root.contains("world") && root.at("world").contains("npcs")) {
        for (auto& npc : root.at("world").at("npcs")) {
            ensureObject(npc, "combatStyleLevels");
            if (!npc.contains("fightingGroup") || !npc.at("fightingGroup").is_string())
                npc["fightingGroup"] = "";
            if (!npc.contains("combatAiTier") || !npc.at("combatAiTier").is_string())
                npc["combatAiTier"] = "trained";
            ensureArray(npc, "offeredActivityIds");
        }
    }
}

void migrateV4ToV5(json& root) {
    // Version 5 adds exchange reserves, activity payout bookkeeping, crafted
    // item currency, and NPC realm metadata.
    ensureObject(root, "townExchange");
    if (root.contains("activity")) {
        auto& activity = root.at("activity");
        activity["trainingCurrency"] = activity.value("trainingCurrency", std::string{"gold"});
        if (!activity.contains("trainingCostPerHour") ||
            !activity.at("trainingCostPerHour").is_number_integer())
            activity["trainingCostPerHour"] = 0;
        for (const char* key : {"completionPaid"}) {
            if (!activity.contains(key) || !activity.at(key).is_boolean())
                activity[key] = false;
        }
        for (const char* key : {"goldPaidThisRun", "spiritStonesPaidThisRun"}) {
            if (!activity.contains(key) || !activity.at(key).is_number_integer())
                activity[key] = 0;
        }
        if (!activity.contains("goldAccumulator") || !activity.at("goldAccumulator").is_number())
            activity["goldAccumulator"] = 0.0;
    }
    if (root.contains("crafting") && root.at("crafting").contains("craftedItems")) {
        for (auto& item : root.at("crafting").at("craftedItems")) {
            if (!item.contains("currency") || !item.at("currency").is_string())
                item["currency"] = "spirit_stones";
        }
    }
    if (root.contains("world") && root.at("world").contains("npcs")) {
        for (auto& npc : root.at("world").at("npcs"))
            if (!npc.contains("realmTier") || !npc.at("realmTier").is_number_integer())
                npc["realmTier"] = 0;
    }
}

void migrateV5ToV6(json& root) {
    // Version 6 turns sleep need into literal hours awake and adds work-based
    // job progress. Old saves start with no banked sleep debt rather than
    // inheriting a cosmetic 0-100 meter as a punitive wake clock.
    const auto ensureHoursAwake = [](json& character) {
        if (!character.contains("needs") || !character.at("needs").is_object())
            character["needs"] = json::object();
        auto& needs = character.at("needs");
        if (!needs.contains("hoursAwake") || !needs.at("hoursAwake").is_number())
            needs["hoursAwake"] = 0.0;
    };
    if (root.contains("character")) ensureHoursAwake(root.at("character"));
    if (root.contains("activity") && root.at("activity").is_object()) {
        auto& activity = root.at("activity");
        if (!activity.contains("workBased") || !activity.at("workBased").is_boolean())
            activity["workBased"] = false;
        for (const char* key : {"requiredWork", "completedWork"}) {
            if (!activity.contains(key) || !activity.at(key).is_number())
                activity[key] = 0.0;
        }
        if (!activity.contains("lastWorkEfficiency") ||
            !activity.at("lastWorkEfficiency").is_number())
            activity["lastWorkEfficiency"] = 1.0;
        if (!activity.contains("spiritStoneAccumulator") ||
            !activity.at("spiritStoneAccumulator").is_number())
            activity["spiritStoneAccumulator"] = 0.0;
        if (!activity.contains("sleepRecoveryMultiplier") ||
            !activity.at("sleepRecoveryMultiplier").is_number())
            activity["sleepRecoveryMultiplier"] =
                activity.value("kind", std::string{"none"}) == "sleep" &&
                activity.value("buildingId", std::string{}).empty()
                ? (1.0 / 3.0) : 1.0;
    }
    if (root.contains("world") && root.at("world").contains("npcs")) {
        for (auto& npc : root.at("world").at("npcs"))
            if (npc.contains("character")) ensureHoursAwake(npc.at("character"));
    }
}

void migrateV6ToV7(json& root) {
    // Version 7 adds the daily town pulse: posted civic jobs and pay terms,
    // town events, and organization task postings. Old saves start with
    // empty boards; the pulse engine deals fresh postings on load.
    ensureObject(root, "townPulse");
    ensureObject(root, "organizationTaskPostings");
    if (!root.contains("organizationTasksPostedDay") ||
        !root.at("organizationTasksPostedDay").is_number())
        root["organizationTasksPostedDay"] = 0;
    if (root.contains("activity") && root.at("activity").is_object()) {
        auto& activity = root.at("activity");
        if (!activity.contains("payMultiplier") ||
            !activity.at("payMultiplier").is_number())
            activity["payMultiplier"] = 1.0;
    }
}

void migrateV7ToV8(json& root) {
    // Version 8 adds learning/cultivation progression state: method XP and
    // flaws, technique flaws, creation meters, custom techniques, NPC favor,
    // outdoor locations, discovery cooldowns, and breakthrough encounters.
    // All containers are optional in the parser, so old saves simply start
    // with empty/default progression state.
    ensureObject(root, "npcFavor");
    ensureObject(root, "discoveryLastDay");
    if (!root.contains("currentLocationId") || !root.at("currentLocationId").is_string())
        root["currentLocationId"] = "";
    if (root.contains("character") && root.at("character").is_object()) {
        auto& character = root.at("character");
        ensureObject(character, "attributeCreationXp");
        ensureObject(character, "affinityCreationXp");
        if (!character.contains("customTechniques") || !character.at("customTechniques").is_array())
            character["customTechniques"] = json::array();
        if (!character.contains("rootMutationCount") ||
            !character.at("rootMutationCount").is_number_integer())
            character["rootMutationCount"] = 0;
    }
}

void migrateV8ToV9(json& root) {
    // Version 9 adds quest journal state. Old saves start with no quests.
    ensureObject(root, "quests");
}

void migrateV9ToV10(json& root) {
    // Version 10 adds owned properties and their storage.
    ensureObject(root, "ownedProperties");
    ensureObject(root, "propertyStorage");
}

void migrateV10ToV11(json& root) {
    // Version 11 adds hardcore mode and the settlement checkpoint snapshot.
    if (!root.contains("hardcoreMode") || !root.at("hardcoreMode").is_boolean())
        root["hardcoreMode"] = false;
    ensureObject(root, "checkpoint");
    auto& checkpoint = root.at("checkpoint");
    if (!checkpoint.contains("has") || !checkpoint.at("has").is_boolean())
        checkpoint["has"] = false;
}

void migrateV11ToV12(json& root) {
    // Version 12 adds the combat technique deck.
    if (!root.contains("techniqueDeck") || !root.at("techniqueDeck").is_array())
        root["techniqueDeck"] = json::array();
}

void migrateV12ToV13(json& root) {
    // Version 13 adds the pending loot pile. Old saves start with no pile.
    ensureObject(root, "pendingLoot");
}

void migrateV13ToV14(json& root) {
    // Version 14 adds discovered hidden sites and the active exploration run.
    if (!root.contains("discoveredSites") || !root.at("discoveredSites").is_array())
        root["discoveredSites"] = json::array();
    if (!root.contains("activeSiteId") || !root.at("activeSiteId").is_string())
        root["activeSiteId"] = "";
    if (!root.contains("activeRoomIndex") || !root.at("activeRoomIndex").is_number())
        root["activeRoomIndex"] = 0;
}

void migrateV14ToV15(json& root) {
    // Version 15 adds rental state to owned properties; missing fields default
    // to owned-outright in the loader, so only the version bump is needed.
    if (!root.contains("ownedProperties") || !root.at("ownedProperties").is_object())
        root["ownedProperties"] = json::object();
}

void migrateV15ToV16(json& root) {
    // Version 16 adds bandit suppression timers to town pulses.
    if (root.contains("townPulse") && root.at("townPulse").is_object()) {
        for (auto& [townId, pulse] : root.at("townPulse").items()) {
            (void)townId;
            if (pulse.is_object() && !pulse.contains("banditSuppressedUntilDay"))
                pulse["banditSuppressedUntilDay"] = 0;
        }
    }
}

void migrateV16ToV17(json& root) {
    // Version 17 adds bounty counters and the deer ecology timer to pulses.
    if (root.contains("townPulse") && root.at("townPulse").is_object()) {
        for (auto& [townId, pulse] : root.at("townPulse").items()) {
            (void)townId;
            if (!pulse.is_object()) continue;
            if (!pulse.contains("pendingBanditBounties")) pulse["pendingBanditBounties"] = 0;
            if (!pulse.contains("pendingBeastBounties")) pulse["pendingBeastBounties"] = 0;
            if (!pulse.contains("deerSuppressedUntilDay")) pulse["deerSuppressedUntilDay"] = 0;
        }
    }
}

void migrateV17ToV18(json& root) {
    // Version 18 adds the session RNG state; older saves start from the
    // default splitmix seed.
    if (!root.contains("rngState") || !root.at("rngState").is_number_unsigned())
        root["rngState"] = 0x9E3779B97F4A7C15ull;
}

void migrateV18ToV19(json& root) {
    // Version 19 adds intercity road-segment state for waystation travel.
    if (!root.contains("roadSegmentFromTown") || !root.at("roadSegmentFromTown").is_string())
        root["roadSegmentFromTown"] = "";
    if (!root.contains("roadSegmentToTown") || !root.at("roadSegmentToTown").is_string())
        root["roadSegmentToTown"] = "";
    if (!root.contains("roadSegmentTraveledMinutes") ||
        !root.at("roadSegmentTraveledMinutes").is_number())
        root["roadSegmentTraveledMinutes"] = 0;
}

void migrateV19ToV20(json& root) {
    // Version 20 adds timed buffs and cooking experience to characters.
    const auto ensureDefaults = [](json& character) {
        if (!character.is_object()) return;
        if (!character.contains("activeBuffs") || !character.at("activeBuffs").is_array())
            character["activeBuffs"] = json::array();
        if (!character.contains("cookingExperience") ||
            !character.at("cookingExperience").is_number())
            character["cookingExperience"] = 0.0;
    };
    if (root.contains("character")) ensureDefaults(root.at("character"));
    if (root.contains("checkpoint") && root.at("checkpoint").contains("character"))
        ensureDefaults(root.at("checkpoint").at("character"));
}

void migrateV20ToV21(json& root) {
    // Version 21 adds pen animals to owned properties (default empty pens).
    if (root.contains("ownedProperties") && root.at("ownedProperties").is_object()) {
        for (auto& [propertyId, owned] : root.at("ownedProperties").items()) {
            (void)propertyId;
            if (owned.is_object() && !owned.contains("animals"))
                owned["animals"] = json::array();
        }
    }
}

void migrateV21ToV22(json& root) {
    // Version 22 adds visited-location fog state for the travel map.
    if (!root.contains("visitedLocationIds") || !root.at("visitedLocationIds").is_array())
        root["visitedLocationIds"] = json::array();
}

void migrateV22ToV23(json& root) {
    // Version 23 adds pending-death heir state.
    if (!root.contains("deathPending") || !root.at("deathPending").is_boolean())
        root["deathPending"] = false;
    if (!root.contains("deathCause") || !root.at("deathCause").is_string())
        root["deathCause"] = "";
    if (!root.contains("pendingHeirId") || !root.at("pendingHeirId").is_string())
        root["pendingHeirId"] = "";
}

void migrateV23ToV24(json& root) {
    // Version 24 adds per-species prey suppression timers to town pulses.
    if (root.contains("townPulse") && root.at("townPulse").is_object()) {
        for (auto& [townId, pulse] : root.at("townPulse").items()) {
            (void)townId;
            if (pulse.is_object() && !pulse.contains("preySuppressedUntilDay"))
                pulse["preySuppressedUntilDay"] = json::object();
        }
    }
}

void migrateV24ToV25(json& root) {
    // Version 25 adds placed snare traps.
    if (!root.contains("placedTraps") || !root.at("placedTraps").is_array())
        root["placedTraps"] = json::array();
}

void migrateV36ToV37(json& root) {
    // Version 37 adds NPC daily purchase counters. Parsing defaults them.
    (void)root;
}

void migrateV35ToV36(json& root) {
    // Version 36 adds service keeper overrides. Parsing defaults an absent
    // map to empty for older saves.
    (void)root;
}

void migrateV34ToV35(json& root) {
    // Version 35 adds NPC mind fields (drive, exhaustion strikes). Parsing
    // defaults them for older saves; drives re-derive on town ensure.
    (void)root;
}

void migrateV33ToV34(json& root) {
    // Version 34 adds wilderness transit state. Parsing defaults an absent
    // transit to inactive for older saves.
    (void)root;
}

void migrateV32ToV33(json& root) {
    // Version 33 adds exhaustion strikes. Parsing defaults them to zero.
    (void)root;
}

void migrateV31ToV32(json& root) {
    // Version 32 adds the checkpoint crafting snapshot and plot soil
    // quality. Parsing defaults both for older saves.
    (void)root;
}

void migrateV30ToV31(json& root) {
    // Version 31 adds utility-skill proficiency and site chest lock levels.
    // Parsing defaults both to empty/unlocked for older saves.
    (void)root;
}

void migrateV29ToV30(json& root) {
    // Version 30 adds organization relations. Parsing defaults an absent
    // map to empty for older saves.
    (void)root;
}

void migrateV28ToV29(json& root) {
    // Version 29 adds family links (spouse/parents/goals on NPCs, spouse/
    // children/will on characters). Parsing defaults them empty.
    (void)root;
}

void migrateV27ToV28(json& root) {
    // Version 28 adds law comprehension tracks. Parsing defaults an absent
    // map to empty for older saves.
    (void)root;
}

void migrateV26ToV27(json& root) {
    // Version 27 adds per-character ailment lists. Parsing defaults an
    // absent list to empty for older saves.
    (void)root;
}

void migrateV25ToV26(json& root) {
    // Version 26 adds the Qi Recovery profile, cached realm rank, the Divine
    // Sense pool, and persistent physical stamina. Parsing supplies
    // deterministic defaults (C/5 recovery profile, full pools) for older
    // saves, so no field backfill is required here.
    (void)root;
}

void migrateV37ToV38(json& root) {
    // Living Towns: the chronicle starts empty and fights default to manual.
    if (!root.contains("chronicle")) root["chronicle"] = json::array();
    if (!root.contains("autoResolveFights")) root["autoResolveFights"] = false;
}

void migrateV38ToV39(json& root) {
    // Physical towns: per-town door/container/alarm state, the player's
    // in-town position, and soft-consequence jail state.
    if (!root.contains("townSpace")) root["townSpace"] = json::object();
    if (!root.contains("jailedUntilDay")) root["jailedUntilDay"] = 0;
    if (!root.contains("jailTownId")) root["jailTownId"] = "";
}

void migrateV39ToV40(json& root) {
    // Autonomous society: NPCs gain a persisted plan and known facts. Older
    // saves simply start with empty ones.
    if (root.contains("world") && root.at("world").contains("npcs") &&
        root.at("world").at("npcs").is_array()) {
        for (auto& npc : root["world"]["npcs"]) {
            if (!npc.contains("plan")) npc["plan"] = json::object();
            if (!npc.contains("knownFacts")) npc["knownFacts"] = json::array();
            if (!npc.contains("larder")) npc["larder"] = 0;
        }
    }
    if (!root.contains("townTreasury")) root["townTreasury"] = json::object();
}

void migrateV40ToV41(json& root) {    // Farm grids: the old single plot becomes cell (0,0) of a 6x4 farm.
    // Building-specific sizes (Stonebridge 8x5) are applied on first access.
    const long long day = root.contains("world") && root["world"].is_object()
        ? root["world"].value("day", 0LL) : 0LL;
    json farms = json::object();
    const auto defaultCell = [] {
        return json{{"stage", "untilled"}, {"crop", ""}, {"seed", ""},
            {"plantedDay", 0LL}, {"lastWateredDay", -1LL}, {"lastTendedDay", -1LL},
            {"growth", 0.0}, {"fertility", 55.0}, {"moisture", 40.0},
            {"weeds", 0.0}, {"pests", 0.0}, {"tendCount", 0}, {"neglectDays", 0}};
    };
    if (root.contains("farmPlots") && root.at("farmPlots").is_object()) {
        for (const auto& [buildingId, plot] : root.at("farmPlots").items()) {
            json cells = json::array();
            for (int i = 0; i < 24; ++i) cells.push_back(defaultCell());
            const double soilQuality = plot.value("soilQuality", 1.0);
            const std::string crop = plot.value("cropItemId", std::string{});
            const std::string seed = plot.value("seedItemId", std::string{});
            const long long plantedDay = plot.value("plantedDay", 0LL);
            const long long readyDay = plot.value("readyDay", 0LL);
            const long long wateredDay = plot.value("wateredDay", -1LL);
            const int tendCount = plot.value("tendCount", 0);
            json& first = cells[0];
            first["fertility"] = std::clamp(soilQuality * 60.0, 20.0, 100.0);
            first["moisture"] = 60.0;
            if (crop.empty()) {
                first["stage"] = "tilled";
            } else {
                const long long denominator = std::max(1LL, readyDay - plantedDay);
                const double growth = readyDay <= day ? 1.0 : std::clamp(
                    static_cast<double>(day - plantedDay) /
                        static_cast<double>(denominator), 0.0, 1.0);
                first["stage"] = growth >= 1.0 ? "ready" : "growing";
                first["crop"] = crop;
                first["seed"] = seed;
                first["plantedDay"] = plantedDay;
                first["growth"] = growth;
                first["lastWateredDay"] = wateredDay;
                first["lastTendedDay"] = wateredDay;
                first["tendCount"] = std::max(0, tendCount);
            }
            farms[buildingId] = {{"townId", ""}, {"width", 6}, {"height", 4},
                {"cells", cells}};
        }
    }
    root["farms"] = std::move(farms);
    root.erase("farmPlots");
}

void migrateV42ToV43(json& root) {
    // Version 43 adds social affinity, organization project state, and the
    // tavern rumor board. Parsing supplies defaults for absent fields.
    if (!root.contains("organizationWorld")) root["organizationWorld"] = json::object();
    if (root.contains("townPulse") && root.at("townPulse").is_object()) {
        for (auto& [townId, pulse] : root.at("townPulse").items()) {
            (void)townId;
            if (!pulse.is_object()) continue;
            if (!pulse.contains("rumorBoard")) pulse["rumorBoard"] = json::array();
            if (!pulse.contains("rumorBoardDay")) pulse["rumorBoardDay"] = -1;
            if (!pulse.contains("rumorListens")) pulse["rumorListens"] = 0;
            if (!pulse.contains("rumorRoundsBought")) pulse["rumorRoundsBought"] = 0;
        }
    }
}

void migrateV43ToV44(json& root) {
    // Version 44 adds facility grades (home gym) and the per-activity training
    // XP multiplier. Older saves start every facility at grade 1.
    if (root.contains("ownedProperties") && root.at("ownedProperties").is_object()) {
        for (auto& [propertyId, owned] : root.at("ownedProperties").items()) {
            (void)propertyId;
            if (!owned.is_object() || !owned.contains("facilities")) continue;
            for (auto& facility : owned.at("facilities")) {
                if (!facility.is_object()) continue;
                if (!facility.contains("grade")) facility["grade"] = 1;
            }
        }
    }
    if (root.contains("activity") && root.at("activity").is_object()) {
        auto& activity = root.at("activity");
        if (!activity.contains("trainingXpMultiplier"))
            activity["trainingXpMultiplier"] = 1.0;
    }
}

void migrateV44ToV45(json& root) {
    // Version 45 adds regional world-grid position, generated local
    // wilderness state, and per-character environment attunements.
    if (root.contains("currentTownId")) {
        if (!root.contains("worldRegionTownId"))
            root["worldRegionTownId"] = root.at("currentTownId");
        if (!root.contains("localAreaTownId"))
            root["localAreaTownId"] = root.at("currentTownId");
    }
    if (!root.contains("worldGridX")) root["worldGridX"] = 2;
    if (!root.contains("worldGridY")) root["worldGridY"] = 15;
    if (!root.contains("inLocalArea")) root["inLocalArea"] = false;
    if (!root.contains("localAreaX")) root["localAreaX"] = 0;
    if (!root.contains("localAreaY")) root["localAreaY"] = 0;
    if (!root.contains("localAreaBiomeId")) root["localAreaBiomeId"] = "";
    if (!root.contains("localAreaLayer")) root["localAreaLayer"] = "surface";
    if (!root.contains("localPlayerX")) root["localPlayerX"] = 0;
    if (!root.contains("localPlayerY")) root["localPlayerY"] = 0;
    if (root.contains("character") && root.at("character").is_object()) {
        auto& character = root.at("character");
        if (!character.contains("environmentAttunements"))
            character["environmentAttunements"] = json::object();
    }
}

void migrateV47ToV48(json& root) {
    // Version 48 is the anatomy-output scheme: new per-node fields default
    // sensibly (vitality table, zero outputs fall back to stored globals),
    // so no data conversion is required beyond ensuring the containers.
    if (!root.contains("backgroundNpcDead")) root["backgroundNpcDead"] = json::object();
    if (!root.contains("wildBeastKills")) root["wildBeastKills"] = json::object();
}

void migrateV49ToV50(json& root) {
    // Version 50: persistent lit fires (campfires/hearths) with timed batches
    // and ready outputs. Older saves simply start with no fires.
    if (!root.contains("fires") || !root.at("fires").is_array())
        root["fires"] = json::array();
}

void migrateV48ToV49(json& root) {
    // Version 49: sensory/soul outputs, Head 40 / Eyes 5 / Ears 5 health,
    // limb-only dismemberment with non-limb destroyed state, and the compact
    // wilderness director map (old saves start with no entries).
    if (!root.contains("wildernessDirectors"))
        root["wildernessDirectors"] = json::object();
    if (!root.contains("character") || !root.at("character").is_object()) return;
    auto& character = root.at("character");
    if (!character.contains("anatomy") || !character.at("anatomy").is_object()) return;
    auto& anatomy = character.at("anatomy");
    const auto isDismemberable = [](const std::string& id) {
        return id == "left_arm" || id == "right_arm" || id == "left_leg" ||
            id == "right_leg" || id == "tail" || id == "wings";
    };
    const auto isRegion = [](const std::string& id) {
        return id == "torso" || id == "head";
    };
    for (auto& [id, node] : anatomy.items()) {
        if (!node.is_object()) continue;
        const bool head = id == "head";
        const bool sensory = id == "eyes" || id == "ears";
        const bool soul = id == "soul_sea";
        node["baseHealth"] = head ? 40.0 : (sensory ? 5.0 : 50.0);
        node["healthGrowthRate"] = sensory ? 0.0008 : 0.004;
        node["secondary"] = sensory;
        node["destroyed"] = node.value("destroyed", false);
        node["visualOutput"] = node.value("visualOutput", 0.0);
        node["auditoryOutput"] = node.value("auditoryOutput", 0.0);
        node["soulOutput"] = node.value("soulOutput", 0.0);
        if (node.value("dismembered", false) && !isDismemberable(id)) {
            if (!isRegion(id) && !soul) node["destroyed"] = true;
            node["dismembered"] = false;
        }
        if (head) {
            const double oldMaximum = std::max(0.001, node.value("maximumIntegrity", 50.0));
            const double oldIntegrity = std::max(0.0, node.value("integrity", oldMaximum));
            const double frac = std::clamp(oldIntegrity / oldMaximum, 0.0, 1.0);
            node["maximumIntegrity"] = 40.0;
            node["integrity"] = 40.0 * frac;
            if (!node.contains("visualOutput") || node.value("visualOutput", 0.0) <= 0.0)
                node["visualOutput"] = 5.0;
            if (!node.contains("auditoryOutput") || node.value("auditoryOutput", 0.0) <= 0.0)
                node["auditoryOutput"] = 5.0;
        }
        if (soul && node.value("soulOutput", 0.0) <= 0.0)
            node["soulOutput"] = 5.0;
    }
    const auto ensureSensory = [&](const char* id, const char* name) {
        if (anatomy.contains(id)) return;
        anatomy[id] = {
            {"id", id}, {"name", name}, {"category", "sense"}, {"weight", 0.25},
            {"soulNode", false}, {"integrity", 5.0}, {"maximumIntegrity", 5.0},
            {"efficiency", 1.0}, {"effects", json::object()}, {"vitality", 0.0},
            {"strengthOutput", 0.0}, {"dexterityOutput", 0.0},
            {"visualOutput", 0.0}, {"auditoryOutput", 0.0}, {"soulOutput", 0.0},
            {"healthTraining", 0.0}, {"baseHealth", 5.0}, {"healthGrowthRate", 0.0008},
            {"secondary", true}, {"dismembered", false}, {"destroyed", false}
        };
    };
    ensureSensory("eyes", "Eyes");
    ensureSensory("ears", "Ears");
}

void migrateV46ToV47(json& root) {
    // Version 47 adds background-populace and wild-beast kill tombstones.
    if (!root.contains("backgroundNpcDead")) root["backgroundNpcDead"] = json::object();
    if (!root.contains("wildBeastKills")) root["wildBeastKills"] = json::object();
}

void migrateV45ToV46(json& root) {
    // Version 46 adds the authored-wilds committed walk cell.
    if (!root.contains("wildsPlayerX")) root["wildsPlayerX"] = -1;
    if (!root.contains("wildsPlayerY")) root["wildsPlayerY"] = -1;
    if (!root.contains("wildsPlayerLocationId"))
        root["wildsPlayerLocationId"] = "";
}

void migrateV50ToV51(json& root) {
    // Version 51: per-node defense allocation/armor metadata and a separate
    // base maximum Qi with live Meridian quality/condition multipliers.
    if (!root.contains("character") || !root.at("character").is_object()) return;
    auto& character = root.at("character");
    if (!character.contains("cultivation") || !character.at("cultivation").is_object())
        character["cultivation"] = json::object();
    auto& cultivation = character.at("cultivation");
    const double oldMaximumQi = cultivation.value("maximumQi", 1.0);
    if (!cultivation.contains("baseMaximumQi"))
        cultivation["baseMaximumQi"] = oldMaximumQi;
    if (!cultivation.contains("maximumQiSyncValue"))
        cultivation["maximumQiSyncValue"] = oldMaximumQi;

    double meridianMultiplierValue = 1.0;
    if (character.contains("anatomy") && character.at("anatomy").is_object()) {
        auto& anatomy = character.at("anatomy");
        for (auto& [id, node] : anatomy.items()) {
            if (!node.is_object()) continue;
            if (!node.contains("defenseAllocation"))
                node["defenseAllocation"] = core::defaultAnatomyDefenseAllocation(id);
            if (!node.contains("protectedBy"))
                node["protectedBy"] = core::defaultAnatomyProtectedBy(id);
            if (!node.contains("healthPool"))
                node["healthPool"] = core::defaultAnatomyHealthPool(id);
            if (!node.contains("targetable"))
                node["targetable"] = core::defaultAnatomyTargetable(id);
            if (!node.contains("meridianChannel"))
                node["meridianChannel"] = id == "meridians";
            if (!node.contains("baseMeridianQuality"))
                node["baseMeridianQuality"] = 1.0;
            if (!node.contains("meridianQuality"))
                node["meridianQuality"] = 1.0;
        }
        if (anatomy.contains("meridians") && anatomy.at("meridians").is_object()) {
            auto& meridian = anatomy.at("meridians");
            meridian["healthPool"] = false;
            meridian["targetable"] = false;
            meridian["meridianChannel"] = true;
            meridian["integrity"] = 0.0;
            meridian["maximumIntegrity"] = 0.0;
            meridian["vitality"] = 0.0;
            meridian["healthTraining"] = 0.0;
            if (meridian.contains("effects") && meridian.at("effects").is_object())
                meridian.at("effects").erase("qiRecovery");
            if (!meridian.contains("baseMeridianQuality"))
                meridian["baseMeridianQuality"] = 1.0;
            if (!meridian.contains("meridianQuality"))
                meridian["meridianQuality"] = 1.0;
        }
        double weighted = 0.0;
        double totalWeight = 0.0;
        for (const auto& [id, node] : anatomy.items()) {
            if (!node.is_object() || id == "meridians") continue;
            if (node.value("soulNode", false)) continue;
            if (!node.value("healthPool", true)) continue;
            const double weight = std::max(0.0, node.value("weight", 1.0));
            const double maximum = std::max(0.001, node.value("maximumIntegrity", 100.0));
            const double integrity = node.value("integrity", maximum);
            weighted += weight * std::clamp(integrity / maximum, 0.0, 1.0);
            totalWeight += weight;
        }
        if (totalWeight > 0.0) meridianMultiplierValue = std::clamp(weighted / totalWeight, 0.0, 1.0);
    }
    if (!cultivation.contains("baseMaximumQi") || cultivation.at("baseMaximumQi").get<double>() == oldMaximumQi) {
        // Old saves stored only the effective cap; preserve it under the
        // migrated Meridian condition/quality (quality defaults to 1.0).
        cultivation["baseMaximumQi"] = oldMaximumQi / std::max(meridianMultiplierValue, 1.0e-6);
    }
    cultivation["meridianMultiplier"] = meridianMultiplierValue;
}

void migrateV51ToV52(json& root) {
    // Version 52: persisted dynamic shop assortment snapshots. Older saves
    // start empty and regenerate a deterministic assortment on next load.
    ensureObject(root, "townAssortments");
}

void migrateV52ToV53(json& root) {
    // Version 53 adds living-economy ledgers, quest boards/instances,
    // persistent NPC loadout/observation snapshots, gathering pressure, and
    // saved UI preferences. Missing containers default to empty; existing
    // stock, world, NPC, and crafting data are preserved as-is.
    ensureObject(root, "townMarkets");
    ensureArray(root, "caravans");
    ensureObject(root, "buyOrders");
    ensureArray(root, "auctionListings");
    if (!root.contains("nextMarketId") || !root.at("nextMarketId").is_number_integer())
        root["nextMarketId"] = 1;
    ensureObject(root, "questBoards");
    ensureObject(root, "dynamicQuests");
    if (!root.contains("nextQuestInstanceId") || !root.at("nextQuestInstanceId").is_number_integer())
        root["nextQuestInstanceId"] = 1;
    ensureObject(root, "npcLoadoutStates");
    ensureObject(root, "npcObservations");
    ensureObject(root, "gatherPressure");
    ensureObject(root, "gatherPressureDay");
    ensureObject(root, "uiFilters");
    ensureArray(root, "grantedPromotionKits");
}

void migrateV53ToV54(json& root) {
    // Version 54: owned land farm plots use the same per-bed FarmState grid as
    // town farm buildings. Convert legacy single-crop property records into
    // cell (0,0) of a default grid; GameSession resizes the grid to the
    // parcel's configured size on first access. Existing farm grids win.
    ensureObject(root, "farms");
    const long long day = root.contains("world") && root["world"].is_object()
        ? root["world"].value("day", 0LL) : 0LL;
    if (!root.contains("ownedProperties") || !root.at("ownedProperties").is_object())
        return;
    json& farms = root["farms"];
    for (auto& [propertyId, owned] : root.at("ownedProperties").items()) {
        if (!owned.is_object()) continue;
        const std::string crop = owned.value("farmCropId", std::string{});
        const long long plantedDay = owned.value("farmPlantedDay", -1LL);
        const long long readyDay = owned.value("farmReadyDay", 0LL);
        if (!crop.empty() &&
            (!farms.contains(propertyId) || !farms.at(propertyId).is_object())) {
            const auto defaultCell = [] {
                return json{{"stage", "untilled"}, {"crop", ""}, {"seed", ""},
                    {"plantedDay", 0LL}, {"lastWateredDay", -1LL},
                    {"lastTendedDay", -1LL}, {"growth", 0.0},
                    {"fertility", 55.0}, {"moisture", 50.0},
                    {"weeds", 0.0}, {"pests", 0.0},
                    {"tendCount", 0}, {"neglectDays", 0}};
            };
            json cells = json::array();
            for (int i = 0; i < 24; ++i) cells.push_back(defaultCell());
            double growth = 0.0;
            if (readyDay > 0 && day >= readyDay) {
                growth = 1.0;
            } else if (readyDay > plantedDay && plantedDay >= 0 && day > plantedDay) {
                growth = std::clamp(
                    static_cast<double>(day - plantedDay) /
                        static_cast<double>(readyDay - plantedDay), 0.0, 1.0);
            }
            const char* stage = growth >= 1.0 ? "ready"
                : growth >= 0.75 ? "ripening"
                : growth >= 0.30 ? "growing"
                : growth >= 0.10 ? "sprout" : "seeded";
            json& first = cells[0];
            first["stage"] = stage;
            first["crop"] = crop;
            first["plantedDay"] = std::max(0LL, plantedDay);
            first["growth"] = growth;
            first["fertility"] = 60.0;
            first["moisture"] = 50.0;
            farms[propertyId] = {{"townId", ""}, {"width", 6},
                {"height", 4}, {"cells", std::move(cells)}};
        }
        owned.erase("farmCropId");
        owned.erase("farmPlantedDay");
        owned.erase("farmReadyDay");
    }
}

void migrateV54ToV55(json& root) {
    // Version 55 (isometric-v4): additive business/politics fields. Existing
    // property, farm, shop, gear, and crafting records are preserved exactly;
    // missing fields simply take neutral defaults in the parser.
    if (root.contains("ownedProperties") && root.at("ownedProperties").is_object()) {
        for (auto& [propertyId, owned] : root.at("ownedProperties").items()) {
            (void)propertyId;
            if (!owned.is_object()) continue;
            if (!owned.contains("lastFacilityIncome")) owned["lastFacilityIncome"] = 0;
            if (!owned.contains("lastFacilityIncomeDay"))
                owned["lastFacilityIncomeDay"] = -1;
            if (!owned.contains("facilityIncomeLifetime"))
                owned["facilityIncomeLifetime"] = 0;
        }
    }
    if (root.contains("shop") && root.at("shop").is_object()) {
        auto& shop = root["shop"];
        if (!shop.contains("supplyPropertyId")) shop["supplyPropertyId"] = "";
        if (!shop.contains("autoSupplyEnabled")) shop["autoSupplyEnabled"] = false;
        if (!shop.contains("autoSupplyTarget")) shop["autoSupplyTarget"] = 5;
        if (!shop.contains("lastAutoSupplyDay")) shop["lastAutoSupplyDay"] = -1;
        if (!shop.contains("autoSuppliedLast")) shop["autoSuppliedLast"] = 0;
    }
    if (root.contains("organizationWorld") &&
        root.at("organizationWorld").is_object()) {
        for (auto& [orgId, world] : root.at("organizationWorld").items()) {
            (void)orgId;
            if (!world.is_object()) continue;
            if (!world.contains("patronInfluence")) world["patronInfluence"] = 0.0;
            if (!world.contains("rivalInfluence")) world["rivalInfluence"] = 0.0;
            if (!world.contains("politicalStability")) world["politicalStability"] = 50.0;
            if (!world.contains("lastPowerShiftDay"))
                world["lastPowerShiftDay"] = -1000000LL;
            if (!world.contains("lastPoliticalEvent")) world["lastPoliticalEvent"] = "";
        }
    }
}

void migrateV55ToV56(json& root) {
    // Version 56 (blood/toxin/aging/alchemy): every stored character gains
    // the blood pool at full plus empty bleed/toxin/ledger maps. Recursive
    // walk covers the player and every embedded NPC character. Existing
    // gear, stock, farm, crafting, and inventory records are untouched;
    // computed aging/blood debuffs are never serialized.
    const std::function<void(json&)> ensureCharacter = [&ensureCharacter](json& node) {
        if (node.is_object()) {
            const bool isCharacter = node.contains("anatomy") && node.at("anatomy").is_object() &&
                node.contains("attributes");
            if (isCharacter) {
                auto& anatomy = node.at("anatomy");
                if (!anatomy.contains("blood")) {
                    anatomy["blood"] = {
                        {"id", "blood"}, {"name", "Blood"}, {"category", "blood"},
                        {"weight", 0.0}, {"soulNode", false}, {"integrity", 100.0},
                        {"maximumIntegrity", 100.0}, {"efficiency", 1.0},
                        {"effects", json::object()}, {"vitality", 0.0},
                        {"vitalityDefined", true}, {"bloodNode", true},
                        {"strengthOutput", 0.0}, {"dexterityOutput", 0.0},
                        {"visualOutput", 0.0}, {"auditoryOutput", 0.0}, {"soulOutput", 0.0},
                        {"healthTraining", 0.0}, {"baseHealth", 100.0},
                        {"healthGrowthRate", 0.004}, {"secondary", true},
                        {"protectedBy", ""}, {"defenseAllocation", 0.0},
                        {"healthPool", true}, {"targetable", false},
                        {"meridianChannel", false}, {"baseMeridianQuality", 1.0},
                        {"meridianQuality", 1.0}, {"dismembered", false},
                        {"destroyed", false}};
                } else if (anatomy.at("blood").is_object()) {
                    auto& blood = anatomy.at("blood");
                    if (!blood.contains("vitalityDefined")) blood["vitalityDefined"] = true;
                    if (!blood.contains("bloodNode")) blood["bloodNode"] = true;
                    if (!blood.contains("vitality")) blood["vitality"] = 0.0;
                }
                if (!node.contains("bloodLossByPart")) node["bloodLossByPart"] = json::object();
                if (!node.contains("toxinsByPart")) node["toxinsByPart"] = json::object();
                if (!node.contains("medicineContribution")) node["medicineContribution"] = json::object();
                if (!node.contains("bloodTickCarryHours")) node["bloodTickCarryHours"] = 0.0;
                if (!node.contains("bloodHarvested")) node["bloodHarvested"] = false;
            }
            for (auto& [key, value] : node.items()) {
                (void)key;
                ensureCharacter(value);
            }
        } else if (node.is_array()) {
            for (auto& value : node) ensureCharacter(value);
        }
    };
    ensureCharacter(root);
}

void migrate(json& root, int fromVersion, int toVersion) {
    for (int version = fromVersion; version < toVersion; ++version) {
        switch (version) {
            case 1: migrateV1ToV2(root); break;
            case 2: migrateV2ToV3(root); break;
            case 3: migrateV3ToV4(root); break;
            case 4: migrateV4ToV5(root); break;
            case 5: migrateV5ToV6(root); break;
            case 6: migrateV6ToV7(root); break;
            case 7: migrateV7ToV8(root); break;
            case 8: migrateV8ToV9(root); break;
            case 9: migrateV9ToV10(root); break;
            case 10: migrateV10ToV11(root); break;
            case 11: migrateV11ToV12(root); break;
            case 12: migrateV12ToV13(root); break;
            case 13: migrateV13ToV14(root); break;
            case 14: migrateV14ToV15(root); break;
            case 15: migrateV15ToV16(root); break;
            case 16: migrateV16ToV17(root); break;
            case 17: migrateV17ToV18(root); break;
            case 18: migrateV18ToV19(root); break;
            case 19: migrateV19ToV20(root); break;
            case 20: migrateV20ToV21(root); break;
            case 21: migrateV21ToV22(root); break;
            case 22: migrateV22ToV23(root); break;
            case 23: migrateV23ToV24(root); break;
            case 24: migrateV24ToV25(root); break;
            case 25: migrateV25ToV26(root); break;
            case 26: migrateV26ToV27(root); break;
            case 27: migrateV27ToV28(root); break;
            case 28: migrateV28ToV29(root); break;
            case 29: migrateV29ToV30(root); break;
            case 30: migrateV30ToV31(root); break;
            case 31: migrateV31ToV32(root); break;
            case 32: migrateV32ToV33(root); break;
            case 33: migrateV33ToV34(root); break;
            case 34: migrateV34ToV35(root); break;
            case 35: migrateV35ToV36(root); break;
            case 36: migrateV36ToV37(root); break;
            case 37: migrateV37ToV38(root); break;
            case 38: migrateV38ToV39(root); break;
            case 39: migrateV39ToV40(root); break;
            case 40: migrateV40ToV41(root); break;
            case 41: break; // v42 adds employment fields with defaults.
            case 42: migrateV42ToV43(root); break;
            case 43: migrateV43ToV44(root); break;
            case 44: migrateV44ToV45(root); break;
            case 45: migrateV45ToV46(root); break;
            case 46: migrateV46ToV47(root); break;
            case 47: migrateV47ToV48(root); break;
            case 48: migrateV48ToV49(root); break;
            case 49: migrateV49ToV50(root); break;
            case 50: migrateV50ToV51(root); break;
            case 51: migrateV51ToV52(root); break;
            case 52: migrateV52ToV53(root); break;
            case 53: migrateV53ToV54(root); break;
            case 54: migrateV54ToV55(root); break;
            case 55: migrateV55ToV56(root); break;
            default: throw std::runtime_error("No save migration from schema version " +
                std::to_string(version));
        }
        root["schemaVersion"] = version + 1;
    }
}

json toJson(const core::AttributeState& attribute) {
    return {{"id", attribute.id}, {"name", attribute.name}, {"value", attribute.value},
            {"potentialGrade", attribute.potentialGrade}, {"experience", attribute.experience}};
}

core::AttributeState attributeFromJson(const json& source) {
    core::AttributeState attribute;
    attribute.id = source.value("id", std::string{});
    attribute.name = source.value("name", attribute.id);
    attribute.value = source.value("value", 0.0);
    attribute.potentialGrade = source.value("potentialGrade", std::string{"C"});
    attribute.experience = source.value("experience", 0.0);
    return attribute;
}

json toJson(const core::AffinityState& affinity) {
    return {{"elementId", affinity.elementId}, {"grade", affinity.grade}, {"currentValue", affinity.currentValue},
            {"experience", affinity.experience}, {"learningSpeed", affinity.learningSpeed},
            {"resistance", affinity.resistance}, {"comprehension", affinity.comprehension}};
}

json toJson(const core::NeedsState& needs) {
    return {{"hunger", needs.hunger}, {"sleepNeed", needs.sleepNeed},
            {"hoursAwake", needs.hoursAwake},
            {"consecutiveSleepHours", needs.consecutiveSleepHours},
            {"physicalFatigue", needs.physicalFatigue}, {"mentalFatigue", needs.mentalFatigue}};
}

core::NeedsState needsFromJson(const json& source) {
    core::NeedsState needs;
    needs.hunger = std::clamp(source.value("hunger", 0.0), 0.0, 100.0);
    needs.sleepNeed = std::clamp(source.value("sleepNeed", 0.0), 0.0, 100.0);
    needs.hoursAwake = std::clamp(source.value("hoursAwake", 0.0), 0.0, 1.0e9);
    needs.consecutiveSleepHours = std::clamp(
        source.value("consecutiveSleepHours", 0.0), 0.0, 1.0e9);
    needs.physicalFatigue = std::clamp(source.value("physicalFatigue", 100.0), 0.0, 100.0);
    needs.mentalFatigue = std::clamp(source.value("mentalFatigue", 100.0), 0.0, 100.0);
    return needs;
}

json toJson(const core::Injury& injury) {
    return {{"id", injury.id}, {"type", injury.type}, {"anatomyNode", injury.anatomyNode},
            {"severity", core::injurySeverityId(injury.severity)},
            {"healingHoursRemaining", injury.healingHoursRemaining},
            {"totalHealingHours", injury.totalHealingHours},
            {"requiresTreatment", injury.requiresTreatment}, {"treated", injury.treated},
            {"description", injury.description}};
}

json toJson(const core::Ailment& ailment) {
    return {{"id", ailment.id}, {"kind", ailment.kind},
            {"severity", core::injurySeverityId(ailment.severity)},
            {"hoursRemaining", ailment.hoursRemaining},
            {"totalHours", ailment.totalHours}, {"source", ailment.source},
            {"cureTag", ailment.cureTag}, {"description", ailment.description}};
}

core::Ailment ailmentFromJson(const json& source) {
    core::Ailment ailment;
    ailment.id = source.value("id", std::string{});
    ailment.kind = source.value("kind", std::string{"sickness"});
    ailment.severity =
        core::injurySeverityFromId(source.value("severity", std::string{"minor"}));
    ailment.hoursRemaining = source.value("hoursRemaining", 0.0);
    ailment.totalHours = source.value("totalHours", 0.0);
    ailment.source = source.value("source", std::string{});
    ailment.cureTag = source.value("cureTag", std::string{});
    ailment.description = source.value("description", std::string{});
    return ailment;
}

core::Injury injuryFromJson(const json& source) {
    core::Injury injury;
    injury.id = source.value("id", std::string{});
    injury.type = source.value("type", std::string{});
    injury.anatomyNode = source.value("anatomyNode", std::string{});
    injury.severity = core::injurySeverityFromId(source.value("severity", std::string{"minor"}));
    injury.healingHoursRemaining = std::max(0.0, source.value("healingHoursRemaining", 0.0));
    injury.totalHealingHours = std::max(0.0, source.value("totalHealingHours", 0.0));
    injury.requiresTreatment = source.value("requiresTreatment", false);
    injury.treated = source.value("treated", false);
    injury.description = source.value("description", std::string{});
    return injury;
}

json toJson(const core::TechniqueMasteryState& mastery) {
    return {{"techniqueId", mastery.techniqueId}, {"rank", mastery.rank},
            {"masteryLevel", mastery.masteryLevel},
            {"masteryExperience", mastery.masteryExperience},
            {"flawed", mastery.flawed}, {"flawSeverity", mastery.flawSeverity},
            {"flawRevealed", mastery.flawRevealed},
            {"sourceRank", mastery.sourceRank}};
}

core::TechniqueMasteryState techniqueMasteryFromJson(const json& source) {
    core::TechniqueMasteryState mastery;
    mastery.techniqueId = source.value("techniqueId", std::string{});
    mastery.rank = std::max(1, source.value("rank", 1));
    mastery.masteryLevel = std::max(0, source.value("masteryLevel", 0));
    mastery.masteryExperience = std::max(0.0, source.value("masteryExperience", 0.0));
    mastery.flawed = source.value("flawed", false);
    mastery.flawSeverity = std::clamp(source.value("flawSeverity", 0.0), 0.0, 1.0);
    mastery.flawRevealed = source.value("flawRevealed", false);
    mastery.sourceRank = std::max(1, source.value("sourceRank", mastery.rank));
    return mastery;
}

json toJson(const core::CustomTechniqueState& technique) {
    return {{"id", technique.id}, {"name", technique.name}, {"role", technique.role},
            {"description", technique.description}, {"elementId", technique.elementId},
            {"combatStyleId", technique.combatStyleId},
            {"requiredStyleLevel", technique.requiredStyleLevel},
            {"qiCost", technique.qiCost}, {"staminaCost", technique.staminaCost},
            {"speed", technique.speed}, {"physicalDamage", technique.physicalDamage},
            {"soulDamage", technique.soulDamage},
            {"physicalDefense", technique.physicalDefense},
            {"soulDefense", technique.soulDefense},
            {"physicalParry", technique.physicalParry}, {"soulParry", technique.soulParry},
            {"physicalEvade", technique.physicalEvade}, {"soulEvade", technique.soulEvade},
            {"defenseKind", technique.defenseKind},
            {"visualShare", technique.visualShare}, {"auditoryShare", technique.auditoryShare},
            {"soulWeights", technique.soulWeights}, {"rank", technique.rank},
            {"maxLevel", technique.maxLevel},
            {"actuationNode", technique.actuationNode},
            {"requiresFreeHand", technique.requiresFreeHand},
            {"attributeXpPerHour", technique.attributeXpPerHour},
            {"combatAnatomyNodes", technique.combatAnatomyNodes},
            {"derivedFromId", technique.derivedFromId}};
}

core::CustomTechniqueState customTechniqueFromJson(const json& source) {
    core::CustomTechniqueState technique;
    technique.id = source.value("id", std::string{});
    technique.name = source.value("name", technique.id);
    technique.role = source.value("role", std::string{"offense"});
    technique.description = source.value("description", std::string{});
    technique.elementId = source.value("elementId", std::string{});
    technique.combatStyleId = source.value("combatStyleId", std::string{});
    technique.requiredStyleLevel = std::max(0, source.value("requiredStyleLevel", 0));
    technique.qiCost = std::max(0.0, source.value("qiCost", 0.0));
    technique.staminaCost = std::max(0.0, source.value("staminaCost", 0.0));
    technique.speed = std::max(0.01, source.value("speed", 1.0));
    technique.physicalDamage = std::max(0.0, source.value("physicalDamage", 0.0));
    technique.soulDamage = std::max(0.0, source.value("soulDamage", 0.0));
    technique.physicalDefense = std::max(0.0, source.value("physicalDefense", 0.0));
    technique.soulDefense = std::max(0.0, source.value("soulDefense", 0.0));
    technique.physicalParry = std::max(0.0, source.value("physicalParry", 0.0));
    technique.soulParry = std::max(0.0, source.value("soulParry", 0.0));
    technique.physicalEvade = std::max(0.0, source.value("physicalEvade", 0.0));
    technique.soulEvade = std::max(0.0, source.value("soulEvade", 0.0));
    technique.defenseKind = source.value("defenseKind", std::string{});
    technique.visualShare = std::max(0.0, source.value("visualShare", 0.0));
    technique.auditoryShare = std::max(0.0, source.value("auditoryShare", 0.0));
    if (source.contains("soulWeights") && source.at("soulWeights").is_object())
        technique.soulWeights = source.at("soulWeights")
            .get<std::unordered_map<std::string, double>>();
    technique.rank = std::max(1, source.value("rank", 1));
    technique.maxLevel = std::max(1, source.value("maxLevel", 10));
    technique.actuationNode = source.value("actuationNode", std::string{"right_arm"});
    technique.requiresFreeHand = source.value("requiresFreeHand", false);
    if (source.contains("attributeXpPerHour"))
        technique.attributeXpPerHour = source.at("attributeXpPerHour")
            .get<std::unordered_map<std::string, double>>();
    if (source.contains("combatAnatomyNodes"))
        technique.combatAnatomyNodes = source.at("combatAnatomyNodes")
            .get<std::vector<std::string>>();
    technique.derivedFromId = source.value("derivedFromId", std::string{});
    return technique;
}

core::AffinityState affinityFromJson(const json& source) {
    core::AffinityState affinity;
    affinity.elementId = source.value("elementId", std::string{});
    affinity.grade = source.value("grade", std::string{"C"});
    affinity.currentValue = source.value("currentValue", 0.0);
    affinity.experience = source.value("experience", 0.0);
    affinity.learningSpeed = source.value("learningSpeed", 1.0);
    affinity.resistance = source.value("resistance", 1.0);
    affinity.comprehension = source.value("comprehension", 1.0);
    return affinity;
}

json toJson(const core::CultivationMethodState& method) {
    return {{"id", method.id}, {"name", method.name}, {"masteryRank", method.masteryRank},
            {"activelyCultivated", method.activelyCultivated},
            {"talentMultiplier", method.talentMultiplier},
            {"attributeGrowthMultipliers", method.attributeGrowthMultipliers},
            {"qiCapacityMultiplier", method.qiCapacityMultiplier},
            {"qiRecoveryMultiplier", method.qiRecoveryMultiplier},
            {"methodExperience", method.methodExperience},
            {"sourceQuality", method.sourceQuality}, {"flawed", method.flawed},
            {"flawSeverity", method.flawSeverity}, {"flawRevealed", method.flawRevealed},
            {"compatibilityTier", method.compatibilityTier}, {"revealed", method.revealed},
            {"lifespanMultiplier", method.lifespanMultiplier},
            {"affinityTrainingMultiplier", method.affinityTrainingMultiplier},
            {"comprehensionMultiplier", method.comprehensionMultiplier}};
}

core::CultivationMethodState methodFromJson(const json& source) {
    core::CultivationMethodState method;
    method.id = source.value("id", std::string{});
    method.name = source.value("name", method.id);
    method.masteryRank = source.value("masteryRank", 0);
    method.methodExperience = std::max(0.0, source.value("methodExperience", 0.0));
    method.sourceQuality = source.value("sourceQuality", std::string{});
    method.flawed = source.value("flawed", false);
    method.flawSeverity = std::clamp(source.value("flawSeverity", 0.0), 0.0, 1.0);
    method.flawRevealed = source.value("flawRevealed", false);
    method.compatibilityTier = std::clamp(source.value("compatibilityTier", 2), 0, 3);
    method.revealed = source.value("revealed", false);
    method.lifespanMultiplier = std::max(0.0, source.value("lifespanMultiplier", 1.0));
    method.affinityTrainingMultiplier =
        std::max(0.0, source.value("affinityTrainingMultiplier", 1.0));
    method.comprehensionMultiplier =
        std::max(0.0, source.value("comprehensionMultiplier", 1.0));
    method.activelyCultivated = source.value("activelyCultivated", false);
    method.talentMultiplier = source.value("talentMultiplier", 0.0);
    if (source.contains("attributeGrowthMultipliers"))
        method.attributeGrowthMultipliers = source.at("attributeGrowthMultipliers")
            .get<std::unordered_map<std::string, double>>();
    method.qiCapacityMultiplier = source.value("qiCapacityMultiplier", 1.0);
    method.qiRecoveryMultiplier = source.value("qiRecoveryMultiplier", 1.0);
    return method;
}

json toJson(const core::Inventory& inventory) {
    json stacks = json::array();
    for (const auto& stack : inventory.stacks) {
        json entry = {{"itemId", stack.itemId}, {"quantity", stack.quantity},
            {"durability", stack.durability}, {"runes", stack.runes},
            {"instanceId", stack.instanceId},
            {"customTechniqueId", stack.customTechniqueId},
            {"stolen", stack.stolen}, {"stolenDay", stack.stolenDay}};
        if (stack.customTechnique) entry["customTechnique"] = toJson(*stack.customTechnique);
        stacks.push_back(std::move(entry));
    }
    return {{"maximumWeight", inventory.maximumWeight},
            {"strengthCarryBonus", inventory.strengthCarryBonus},
            {"carriedWeight", inventory.carriedWeight},
            {"stacks", stacks}, {"equipmentSlots", inventory.equipmentSlots},
            {"nextInstanceSerial", inventory.nextInstanceSerial}};
}

core::Inventory inventoryFromJson(const json& source) {
    core::Inventory inventory;
    inventory.maximumWeight = source.value("maximumWeight", 100.0);
    inventory.strengthCarryBonus = source.value("strengthCarryBonus", 0.0);
    inventory.carriedWeight = source.value("carriedWeight", 0.0);
    if (source.contains("stacks")) {
        for (const auto& stackJson : source.at("stacks")) {
            core::InventoryStack stack;
            stack.itemId = stackJson.value("itemId", std::string{});
            stack.quantity = stackJson.value("quantity", 0);
            stack.durability = stackJson.value("durability", 100);
            stack.instanceId = stackJson.value("instanceId", std::string{});
            stack.customTechniqueId = stackJson.value("customTechniqueId", std::string{});
            stack.stolen = stackJson.value("stolen", false);
            stack.stolenDay = stackJson.value("stolenDay", 0LL);
            if (stackJson.contains("customTechnique"))
                stack.customTechnique = customTechniqueFromJson(stackJson.at("customTechnique"));
            if (stackJson.contains("runes"))
                stack.runes = stackJson.at("runes").get<std::vector<std::string>>();
            if (!stack.itemId.empty() && stack.quantity > 0) inventory.stacks.push_back(std::move(stack));
        }
    }
    if (source.contains("equipmentSlots"))
        inventory.equipmentSlots = source.at("equipmentSlots").get<std::unordered_map<std::string, std::string>>();
    inventory.nextInstanceSerial = std::max(1, source.value("nextInstanceSerial", 1));
    return inventory;
}

json toJson(const core::QualityProfile& quality) {
    return {{"grade", quality.grade}, {"purity", quality.purity}, {"maturity", quality.maturity},
            {"contamination", quality.contamination}, {"moisture", quality.moisture},
            {"damage", quality.damage}, {"structuralIntegrity", quality.structuralIntegrity},
            {"spiritualCoherence", quality.spiritualCoherence}};
}

core::QualityProfile qualityFromJson(const json& source) {
    core::QualityProfile quality;
    quality.grade = source.value("grade", std::string{"C"});
    quality.purity = std::clamp(source.value("purity", 0.8), 0.0, 1.0);
    quality.maturity = std::clamp(source.value("maturity", 0.8), 0.0, 1.0);
    quality.contamination = std::clamp(source.value("contamination", 0.0), 0.0, 1.0);
    quality.moisture = std::clamp(source.value("moisture", 0.0), 0.0, 1.0);
    quality.damage = std::clamp(source.value("damage", 0.0), 0.0, 1.0);
    quality.structuralIntegrity = std::clamp(source.value("structuralIntegrity", 1.0), 0.0, 1.0);
    quality.spiritualCoherence = std::clamp(source.value("spiritualCoherence", 0.8), 0.0, 1.0);
    return quality;
}

json toJson(const core::MaterialLot& lot) {
    return {{"materialId", lot.materialId}, {"quantity", lot.quantity}};
}

core::MaterialLot materialLotFromJson(const json& source) {
    return {source.value("materialId", std::string{}), source.value("quantity", 0.0)};
}

json toJson(const core::ExecutionScores& scores) {
    return {{"accuracy", scores.accuracy}, {"timing", scores.timing},
            {"stability", scores.stability}, {"precision", scores.precision},
            {"qiBinding", scores.qiBinding}, {"overwork", scores.overwork}};
}

core::ExecutionScores executionScoresFromJson(const json& source) {
    core::ExecutionScores scores;
    scores.accuracy = source.value("accuracy", 0.5);
    scores.timing = source.value("timing", 0.5);
    scores.stability = source.value("stability", 0.5);
    scores.precision = source.value("precision", 0.5);
    scores.qiBinding = source.value("qiBinding", 0.5);
    scores.overwork = source.value("overwork", 0.0);
    return scores;
}

json toJson(const core::ProcessPlan& plan) {
    return {{"operations", plan.operations},
            {"operationAmounts", plan.operationAmounts},
            {"scores", toJson(plan.scores)}};
}

core::ProcessPlan processPlanFromJson(const json& source) {
    core::ProcessPlan plan;
    if (source.contains("operations"))
        plan.operations = source.at("operations").get<std::vector<std::string>>();
    if (source.contains("operationAmounts"))
        plan.operationAmounts = source.at("operationAmounts").get<std::vector<double>>();
    if (source.contains("scores")) plan.scores = executionScoresFromJson(source.at("scores"));
    return plan;
}

json toJson(const core::Batch& batch) {
    return {{"lots", [&]() { json values = json::array(); for (const auto& lot : batch.lots) values.push_back(toJson(lot)); return values; }()},
            {"composition", batch.composition}, {"traits", batch.traits},
            {"properties", batch.properties}, {"quality", toJson(batch.quality)},
            {"potency", batch.potency}, {"spiritualDensity", batch.spiritualDensity},
            {"mass", batch.mass}, {"inputMass", batch.inputMass},
            {"inputPotency", batch.inputPotency},
            {"inputSpiritualDensity", batch.inputSpiritualDensity},
            {"inputQuality", toJson(batch.inputQuality)}, {"tags", batch.tags},
            {"roles", batch.roles}, {"processHistory", batch.processHistory},
            {"defects", batch.defects}, {"byproducts", batch.byproducts}};
}

core::Batch batchFromJson(const json& source) {
    core::Batch batch;
    if (source.contains("lots"))
        for (const auto& lot : source.at("lots")) batch.lots.push_back(materialLotFromJson(lot));
    if (source.contains("composition"))
        batch.composition = source.at("composition").get<std::unordered_map<std::string, double>>();
    if (source.contains("traits"))
        batch.traits = source.at("traits").get<std::unordered_map<std::string, double>>();
    if (source.contains("properties"))
        batch.properties = source.at("properties").get<std::unordered_map<std::string, double>>();
    if (source.contains("quality")) batch.quality = qualityFromJson(source.at("quality"));
    batch.potency = source.value("potency", 0.0);
    batch.spiritualDensity = source.value("spiritualDensity", 0.0);
    batch.mass = source.value("mass", 0.0);
    batch.inputMass = source.value("inputMass", 0.0);
    batch.inputPotency = source.value("inputPotency", 0.0);
    batch.inputSpiritualDensity = source.value("inputSpiritualDensity", 0.0);
    if (source.contains("inputQuality")) batch.inputQuality = qualityFromJson(source.at("inputQuality"));
    if (source.contains("tags")) batch.tags = source.at("tags").get<std::vector<std::string>>();
    if (source.contains("roles")) batch.roles = source.at("roles").get<std::vector<std::string>>();
    if (source.contains("processHistory"))
        batch.processHistory = source.at("processHistory").get<std::vector<std::string>>();
    if (source.contains("defects")) batch.defects = source.at("defects").get<std::vector<std::string>>();
    if (source.contains("byproducts"))
        batch.byproducts = source.at("byproducts").get<std::vector<std::string>>();
    return batch;
}

json toJson(const core::CraftedItemInstance& item) {
    return {{"instanceId", item.instanceId}, {"family", item.family},
            {"templateId", item.templateId}, {"name", item.name},
            {"qualityGrade", item.qualityGrade}, {"creatorId", item.creatorId},
            {"fingerprint", item.fingerprint}, {"quality", toJson(item.quality)},
            {"traits", item.traits}, {"properties", item.properties},
            {"traitsGranted", item.traitsGranted}, {"stats", item.stats},
            {"defects", item.defects}, {"processHistory", item.processHistory},
            {"durability", item.durability}, {"maximumDurability", item.maximumDurability},
            {"tier", item.tier}, {"rarity", item.rarity}, {"value", item.value},
            {"currency", core::currencyId(item.currency)},
            {"attributeRequirements", item.attributeRequirements},
            {"unidentified", item.unidentified}, {"renamed", item.renamed},
            {"baseName", item.baseName}, {"matchedSchematicId", item.matchedSchematicId}};
}

core::CraftedItemInstance craftedItemFromJson(const json& source) {
    core::CraftedItemInstance item;
    item.instanceId = source.value("instanceId", std::string{});
    item.family = source.value("family", std::string{});
    item.templateId = source.value("templateId", std::string{});
    item.name = source.value("name", std::string{});
    item.qualityGrade = source.value("qualityGrade", std::string{"C"});
    item.creatorId = source.value("creatorId", std::string{});
    item.fingerprint = source.value("fingerprint", std::string{});
    if (source.contains("quality")) item.quality = qualityFromJson(source.at("quality"));
    if (source.contains("traits"))
        item.traits = source.at("traits").get<std::unordered_map<std::string, double>>();
    if (source.contains("properties"))
        item.properties = source.at("properties").get<std::unordered_map<std::string, double>>();
    if (source.contains("traitsGranted"))
        item.traitsGranted = source.at("traitsGranted").get<std::unordered_map<std::string, double>>();
    if (source.contains("stats"))
        item.stats = source.at("stats").get<std::unordered_map<std::string, double>>();
    if (source.contains("defects")) item.defects = source.at("defects").get<std::vector<std::string>>();
    if (source.contains("processHistory"))
        item.processHistory = source.at("processHistory").get<std::vector<std::string>>();
    item.durability = source.value("durability", 0);
    item.maximumDurability = source.value("maximumDurability", 0);
    item.tier = source.value("tier", 0);
    item.rarity = source.value("rarity", std::string{"common"});
    item.value = source.value("value", 0);
    item.currency = core::currencyFromId(source.value("currency", std::string{"spirit_stones"}));
    if (source.contains("attributeRequirements"))
        item.attributeRequirements = source.at("attributeRequirements")
            .get<std::unordered_map<std::string, double>>();
    item.unidentified = source.value("unidentified", false);
    item.renamed = source.value("renamed", false);
    item.baseName = source.value("baseName", item.name);
    item.matchedSchematicId = source.value("matchedSchematicId", std::string{});
    return item;
}

json toJson(const core::ExperimentRecord& record) {
    return {{"schematicId", record.schematicId}, {"family", record.family},
            {"fingerprint", record.fingerprint}, {"success", record.success},
            {"explanation", record.explanation}, {"byproducts", record.byproducts},
            {"defects", record.defects}};
}

core::ExperimentRecord experimentFromJson(const json& source) {
    core::ExperimentRecord record;
    record.schematicId = source.value("schematicId", std::string{});
    record.family = source.value("family", std::string{});
    record.fingerprint = source.value("fingerprint", std::string{});
    record.success = source.value("success", false);
    record.explanation = source.value("explanation", std::string{});
    if (source.contains("byproducts"))
        record.byproducts = source.at("byproducts").get<std::vector<std::string>>();
    if (source.contains("defects"))
        record.defects = source.at("defects").get<std::vector<std::string>>();
    return record;
}

json toJson(const core::AutoCraftProgress& progress) {
    return {{"successes", progress.successes}, {"averageFocus", progress.averageFocus},
            {"averageQuality", progress.averageQuality}, {"efficiency", progress.efficiency},
            {"unlocked", progress.unlocked}};
}

core::AutoCraftProgress autoCraftFromJson(const json& source) {
    core::AutoCraftProgress progress;
    progress.successes = std::max(0, source.value("successes", 0));
    progress.averageFocus = source.value("averageFocus", 0.0);
    progress.averageQuality = source.value("averageQuality", 0.0);
    progress.efficiency = source.value("efficiency", 0.0);
    progress.unlocked = source.value("unlocked", false);
    return progress;
}

json toJson(const core::CraftingKnowledgeState& knowledge) {
    json autoCraft = json::object();
    for (const auto& [schematicId, progress] : knowledge.autoCraft)
        autoCraft[schematicId] = toJson(progress);
    json experiments = json::array();
    for (const auto& record : knowledge.experiments) experiments.push_back(toJson(record));
    return {{"discoveredSchematics", knowledge.discoveredSchematics},
            {"identifiedTemplates", knowledge.identifiedTemplates},
            {"observedMaterialTraits", knowledge.observedMaterialTraits},
            {"knownMaterials", knowledge.knownMaterials},
            {"encounteredMaterials", knowledge.encounteredMaterials},
            {"learnedKnowledgeLists", knowledge.learnedKnowledgeLists},
            {"recipeCrafts", knowledge.recipeCrafts},
            {"recipeLevels", knowledge.recipeLevels},
            {"experiments", experiments},
            {"autoCraft", autoCraft}, {"alchemyLevel", knowledge.alchemyLevel},
            {"forgingLevel", knowledge.forgingLevel},
            {"alchemyExperience", knowledge.alchemyExperience},
            {"forgingExperience", knowledge.forgingExperience}};
}

core::CraftingKnowledgeState knowledgeFromJson(const json& source) {
    core::CraftingKnowledgeState knowledge;
    if (source.contains("discoveredSchematics"))
        knowledge.discoveredSchematics = source.at("discoveredSchematics").get<std::vector<std::string>>();
    if (source.contains("identifiedTemplates"))
        knowledge.identifiedTemplates = source.at("identifiedTemplates").get<std::vector<std::string>>();
    if (source.contains("recipeCrafts"))
        knowledge.recipeCrafts = source.at("recipeCrafts").get<std::unordered_map<std::string, int>>();
    if (source.contains("recipeLevels"))
        knowledge.recipeLevels = source.at("recipeLevels").get<std::unordered_map<std::string, int>>();
    if (source.contains("observedMaterialTraits"))
        knowledge.observedMaterialTraits = source.at("observedMaterialTraits").get<std::vector<std::string>>();
    if (source.contains("knownMaterials"))
        knowledge.knownMaterials = source.at("knownMaterials").get<std::vector<std::string>>();
    if (source.contains("encounteredMaterials"))
        knowledge.encounteredMaterials = source.at("encounteredMaterials").get<std::vector<std::string>>();
    if (source.contains("learnedKnowledgeLists"))
        knowledge.learnedKnowledgeLists = source.at("learnedKnowledgeLists").get<std::vector<std::string>>();
    if (source.contains("experiments"))
        for (const auto& record : source.at("experiments"))
            knowledge.experiments.push_back(experimentFromJson(record));
    if (source.contains("autoCraft"))
        for (const auto& [schematicId, progress] : source.at("autoCraft").items())
            knowledge.autoCraft[schematicId] = autoCraftFromJson(progress);
    knowledge.alchemyLevel = std::max(1, source.value("alchemyLevel", 1));
    knowledge.forgingLevel = std::max(1, source.value("forgingLevel", 1));
    knowledge.alchemyExperience = source.value("alchemyExperience", 0.0);
    knowledge.forgingExperience = source.value("forgingExperience", 0.0);
    return knowledge;
}

json toJson(const core::PausedBatch& paused) {
    return {{"schematicId", paused.schematicId}, {"domain", paused.domain},
            {"lots", [&]() { json values = json::array(); for (const auto& lot : paused.lots) values.push_back(toJson(lot)); return values; }()},
            {"plan", toJson(paused.plan)}, {"nextOperation", paused.nextOperation},
            {"batch", toJson(paused.batch)}, {"scores", toJson(paused.scores)}};
}

core::PausedBatch pausedBatchFromJson(const json& source) {
    core::PausedBatch paused;
    paused.schematicId = source.value("schematicId", std::string{});
    paused.domain = source.value("domain", std::string{});
    if (source.contains("lots"))
        for (const auto& lot : source.at("lots")) paused.lots.push_back(materialLotFromJson(lot));
    if (source.contains("plan")) paused.plan = processPlanFromJson(source.at("plan"));
    paused.nextOperation = source.value("nextOperation", std::size_t{0});
    if (source.contains("batch")) paused.batch = batchFromJson(source.at("batch"));
    if (source.contains("scores")) paused.scores = executionScoresFromJson(source.at("scores"));
    return paused;
}

json toJson(const core::CraftingState& crafting) {
    json items = json::array();
    for (const auto& item : crafting.craftedItems) items.push_back(toJson(item));
    json paused = json::array();
    for (const auto& batch : crafting.pausedBatches) paused.push_back(toJson(batch));
    return {{"knowledge", toJson(crafting.knowledge)},
            {"checkpointKnowledge", toJson(crafting.checkpointKnowledge)},
            {"craftedItems", items}, {"pausedBatches", paused},
            {"nextInstanceNumber", crafting.nextInstanceNumber},
            {"evaluatorVersion", crafting.evaluatorVersion}};
}

core::CraftingState craftingFromJson(const json& source) {
    core::CraftingState crafting;
    if (source.contains("knowledge")) crafting.knowledge = knowledgeFromJson(source.at("knowledge"));
    if (source.contains("checkpointKnowledge"))
        crafting.checkpointKnowledge = knowledgeFromJson(source.at("checkpointKnowledge"));
    if (source.contains("craftedItems"))
        for (const auto& item : source.at("craftedItems"))
            crafting.craftedItems.push_back(craftedItemFromJson(item));
    if (source.contains("pausedBatches"))
        for (const auto& batch : source.at("pausedBatches"))
            crafting.pausedBatches.push_back(pausedBatchFromJson(batch));
    crafting.nextInstanceNumber = std::max(1, source.value("nextInstanceNumber", 1));
    crafting.evaluatorVersion = std::max(1, source.value("evaluatorVersion", 1));
    return crafting;
}

json toJson(const core::AnatomyNodeState& node) {
    return {{"id", node.id}, {"name", node.name}, {"category", node.category}, {"weight", node.weight},
            {"soulNode", node.soulNode}, {"integrity", node.integrity}, {"maximumIntegrity", node.maximumIntegrity},
            {"efficiency", node.efficiency}, {"effects", node.effects},
            {"vitality", node.vitality}, {"strengthOutput", node.strengthOutput},
            {"dexterityOutput", node.dexterityOutput},
            {"visualOutput", node.visualOutput}, {"auditoryOutput", node.auditoryOutput},
            {"soulOutput", node.soulOutput}, {"healthTraining", node.healthTraining},
            {"baseHealth", node.baseHealth}, {"healthGrowthRate", node.healthGrowthRate},
            {"secondary", node.secondary}, {"protectedBy", node.protectedBy},
            {"defenseAllocation", node.defenseAllocation},
            {"healthPool", node.healthPool}, {"targetable", node.targetable},
            {"meridianChannel", node.meridianChannel},
            {"baseMeridianQuality", node.baseMeridianQuality}, {"vitalityDefined", node.vitalityDefined},
            {"bloodNode", node.bloodNode},
            {"meridianQuality", node.meridianQuality},
            {"dismembered", node.dismembered}, {"destroyed", node.destroyed}};
}

core::AnatomyNodeState anatomyNodeFromJson(const json& source) {
    core::AnatomyNodeState node;
    node.id = source.value("id", std::string{});
    node.name = source.value("name", node.id);
    node.category = source.value("category", std::string{});
    node.weight = source.value("weight", 1.0);
    node.soulNode = source.value("soulNode", false);
    node.integrity = source.value("integrity", 100.0);
    node.maximumIntegrity = source.value("maximumIntegrity", 100.0);
    node.efficiency = source.value("efficiency", 1.0);
    node.vitality = source.value("vitality", 0.0);
    node.strengthOutput = source.value("strengthOutput", 0.0);
    node.dexterityOutput = source.value("dexterityOutput", 0.0);
    node.visualOutput = source.value("visualOutput", 0.0);
    node.auditoryOutput = source.value("auditoryOutput", 0.0);
    node.soulOutput = source.value("soulOutput", 0.0);
    node.healthTraining = source.value("healthTraining", 0.0);
    node.baseHealth = source.value("baseHealth", 50.0);
    node.healthGrowthRate = source.value("healthGrowthRate", 0.004);
    node.secondary = source.value("secondary", node.id == "eyes" || node.id == "ears");
    node.protectedBy = source.value("protectedBy",
        core::defaultAnatomyProtectedBy(node.id));
    node.defenseAllocation = source.value("defenseAllocation",
        core::defaultAnatomyDefenseAllocation(node.id));
    node.healthPool = source.value("healthPool", core::defaultAnatomyHealthPool(node.id));
    node.targetable = source.value("targetable", core::defaultAnatomyTargetable(node.id));
    node.meridianChannel = source.value("meridianChannel", node.id == "meridians");
    node.vitalityDefined = source.value("vitalityDefined", node.id == "blood");
    node.bloodNode = source.value("bloodNode", node.id == "blood");
    node.baseMeridianQuality = source.value("baseMeridianQuality", 1.0);
    node.meridianQuality = source.value("meridianQuality", node.baseMeridianQuality);
    if (!node.healthPool) {
        node.integrity = 0.0;
        node.maximumIntegrity = 0.0;
        node.vitality = 0.0;
    }
    node.dismembered = source.value("dismembered", false);
    node.destroyed = source.value("destroyed", false);
    if (source.contains("effects"))
        node.effects = source.at("effects").get<std::unordered_map<std::string, double>>();
    return node;
}

json toJson(const core::ParentRecord& record) {
    return {{"name", record.name}, {"raceId", record.raceId}, {"raceName", record.raceName},
            {"subraceId", record.subraceId}, {"subraceName", record.subraceName}};
}

core::ParentRecord parentFromJson(const json& source) {
    core::ParentRecord record;
    record.name = source.value("name", std::string{});
    record.raceId = source.value("raceId", std::string{});
    record.raceName = source.value("raceName", std::string{});
    record.subraceId = source.value("subraceId", std::string{});
    record.subraceName = source.value("subraceName", std::string{});
    return record;
}

json toJson(const core::AncestryState& ancestry) {
    json traitSources = json::object();
    for (const auto& [attributeId, source] : ancestry.traitSources) traitSources[attributeId] = source;
    return {{"mother", toJson(ancestry.mother)}, {"father", toJson(ancestry.father)},
            {"dominantRaceId", ancestry.dominantRaceId}, {"dominantRaceName", ancestry.dominantRaceName},
            {"dominantSubraceId", ancestry.dominantSubraceId}, {"dominantSubraceName", ancestry.dominantSubraceName},
            {"mixedAncestry", ancestry.mixedAncestry}, {"parentRoll", ancestry.parentRoll},
            {"traitSources", traitSources}, {"outlierTier", static_cast<int>(ancestry.outlierTier)},
            {"summary", ancestry.summary}};
}

core::AncestryState ancestryFromJson(const json& source) {
    core::AncestryState ancestry;
    if (source.contains("mother")) ancestry.mother = parentFromJson(source.at("mother"));
    if (source.contains("father")) ancestry.father = parentFromJson(source.at("father"));
    ancestry.dominantRaceId = source.value("dominantRaceId", std::string{});
    ancestry.dominantRaceName = source.value("dominantRaceName", std::string{});
    ancestry.dominantSubraceId = source.value("dominantSubraceId", std::string{});
    ancestry.dominantSubraceName = source.value("dominantSubraceName", std::string{});
    ancestry.mixedAncestry = source.value("mixedAncestry", false);
    ancestry.parentRoll = source.value("parentRoll", false);
    ancestry.outlierTier = static_cast<core::OutlierTier>(source.value("outlierTier", 0));
    ancestry.summary = source.value("summary", std::string{});
    if (source.contains("traitSources")) {
        for (const auto& [attributeId, value] : source.at("traitSources").items())
            ancestry.traitSources[attributeId] = value.get<std::string>();
    }
    return ancestry;
}

json toJson(const core::SocialProfile& social) {
    json relationships = json::array();
    for (const auto& relationship : social.relationships)
        relationships.push_back({{"otherCharacterId", relationship.otherCharacterId},
            {"namedState", relationship.namedState}, {"rememberedEvents", relationship.rememberedEvents},
            {"affinity", relationship.affinity}, {"familiarity", relationship.familiarity},
            {"lastInteractionDay", relationship.lastInteractionDay},
            {"lastEvent", relationship.lastEvent}});
    json memberships = json::array();
    for (const auto& membership : social.memberships)
        memberships.push_back({{"organizationId", membership.organizationId},
            {"type", static_cast<int>(membership.type)}, {"rankId", membership.rankId},
            {"service", membership.service}, {"reputation", membership.reputation},
            {"contribution", membership.contribution}, {"loyalty", membership.loyalty},
            {"affiliationConcealed", membership.affiliationConcealed},
            {"completedTaskIds", membership.completedTaskIds},
            {"taskCooldownDays", membership.taskCooldownDays},
            {"promotionTaskIds", membership.promotionTaskIds},
            {"promotionCompletedTaskIds", membership.promotionCompletedTaskIds},
            {"rankHistory", membership.rankHistory},
            {"lastPromotionDay", membership.lastPromotionDay},
            {"lastTaskDay", membership.lastTaskDay},
            {"lastStipendDay", membership.lastStipendDay},
            {"rivalHeat", membership.rivalHeat},
            {"affiliationExposed", membership.affiliationExposed}});
    return {{"relationships", relationships}, {"memberships", memberships}};
}

core::SocialProfile socialFromJson(const json& source) {
    core::SocialProfile social;
    if (source.contains("relationships")) {
        for (const auto& relationshipJson : source.at("relationships")) {
            core::Relationship relationship;
            relationship.otherCharacterId = relationshipJson.value("otherCharacterId", std::string{});
            relationship.namedState = relationshipJson.value("namedState", std::string{"acquaintance"});
            relationship.affinity = relationshipJson.value("affinity", 0.0);
            relationship.familiarity = relationshipJson.value("familiarity", 0.0);
            relationship.lastInteractionDay = relationshipJson.value("lastInteractionDay", -1LL);
            relationship.lastEvent = relationshipJson.value("lastEvent", std::string{});
            if (relationshipJson.contains("rememberedEvents"))
                relationship.rememberedEvents = relationshipJson.at("rememberedEvents").get<std::vector<std::string>>();
            social.relationships.push_back(std::move(relationship));
        }
    }
    if (source.contains("memberships")) {
        for (const auto& membershipJson : source.at("memberships")) {
            core::OrganizationMembership membership;
            membership.organizationId = membershipJson.value("organizationId", std::string{});
            membership.type = static_cast<core::OrganizationType>(membershipJson.value("type", 0));
            membership.rankId = membershipJson.value("rankId", std::string{});
            membership.service = membershipJson.value("service", 0.0);
            membership.reputation = membershipJson.value("reputation", 0.0);
            membership.contribution = membershipJson.value("contribution", 0.0);
            membership.loyalty = membershipJson.value("loyalty", 0.0);
            membership.affiliationConcealed = membershipJson.value("affiliationConcealed", false);
            if (membershipJson.contains("completedTaskIds"))
                membership.completedTaskIds =
                    membershipJson.at("completedTaskIds").get<std::vector<std::string>>();
            if (membershipJson.contains("taskCooldownDays"))
                membership.taskCooldownDays =
                    membershipJson.at("taskCooldownDays").get<std::unordered_map<std::string, long long>>();
            if (membershipJson.contains("promotionTaskIds"))
                membership.promotionTaskIds =
                    membershipJson.at("promotionTaskIds").get<std::vector<std::string>>();
            if (membershipJson.contains("promotionCompletedTaskIds"))
                membership.promotionCompletedTaskIds =
                    membershipJson.at("promotionCompletedTaskIds").get<std::vector<std::string>>();
            if (membershipJson.contains("rankHistory"))
                membership.rankHistory =
                    membershipJson.at("rankHistory").get<std::vector<std::string>>();
            membership.lastPromotionDay = membershipJson.value("lastPromotionDay", -1LL);
            membership.lastTaskDay = membershipJson.value("lastTaskDay", -1LL);
            membership.lastStipendDay = membershipJson.value("lastStipendDay", -1LL);
            membership.rivalHeat = membershipJson.value("rivalHeat", 0.0);
            membership.affiliationExposed = membershipJson.value("affiliationExposed", false);
            social.memberships.push_back(std::move(membership));
        }
    }
    return social;
}

json toJson(const core::Character& character) {
    json attributes = json::object();
    for (const auto& [id, attribute] : character.attributes) attributes[id] = toJson(attribute);
    json methodValues = json::object();
    for (const auto& [methodId, values] : character.cultivationMethodAttributeValues)
        methodValues[methodId] = values;
    json affinities = json::object();
    for (const auto& [id, affinity] : character.affinities) affinities[id] = toJson(affinity);
    json methods = json::array();
    for (const auto& method : character.cultivation.methods) methods.push_back(toJson(method));
    json techniqueMastery = json::object();
    for (const auto& [id, mastery] : character.techniqueMastery)
        techniqueMastery[id] = toJson(mastery);
    json combatStyles = json::object();
    for (const auto& [id, style] : character.combatStyles) {
        combatStyles[id] = {{"styleId", style.styleId.empty() ? id : style.styleId},
            {"experience", style.experience}, {"level", style.level},
            {"trainingHours", style.trainingHours}};
    }
    json injuries = json::array();
    for (const auto& injury : character.injuries) injuries.push_back(toJson(injury));
    json ailments = json::array();
    for (const auto& ailment : character.ailments) ailments.push_back(toJson(ailment));
    json customTechniques = json::array();
    for (const auto& technique : character.customTechniques)
        customTechniques.push_back(toJson(technique));
    json anatomy = json::object();
    for (const auto& [id, node] : character.anatomy.nodes) anatomy[id] = toJson(node);

    return {
        {"name", character.name}, {"raceId", character.raceId}, {"raceName", character.raceName},
        {"subraceId", character.subraceId}, {"subraceName", character.subraceName},
        {"backgroundId", character.backgroundId}, {"backgroundName", character.backgroundName},
        {"history", character.history}, {"familyId", character.familyId}, {"lifeStage", character.lifeStage},
        {"age", character.age}, {"elapsedDaysInYear", character.elapsedDaysInYear},
        {"lifespanYears", character.lifespanYears},
        {"maximumLifespan", character.maximumLifespan}, {"rerollsRemaining", character.rerollsRemaining},
        {"spiritStones", character.spiritStones}, {"goldCoins", character.goldCoins},
        {"fame", character.fame}, {"notoriety", character.notoriety},
        {"cookingExperience", character.cookingExperience},
        {"activeBuffs", [&character] {
            json buffs = json::array();
            for (const auto& buff : character.activeBuffs) {
                buffs.push_back({{"id", buff.id}, {"name", buff.name},
                    {"hoursRemaining", buff.hoursRemaining},
                    {"cultivationMultiplier", buff.cultivationMultiplier},
                    {"sleepRecoveryBonus", buff.sleepRecoveryBonus},
                    {"hungerRateMultiplier", buff.hungerRateMultiplier}});
            }
            return buffs;
        }()},
        {"needs", toJson(character.needs)},
        {"movementMultiplier", character.movementMultiplier},
        {"attributes", attributes}, {"cultivationMethodAttributeValues", methodValues},
        {"affinities", affinities},
        {"lawComprehension", character.lawComprehension},
        {"environmentAttunements", character.environmentAttunements},
        {"spiritualRoot", {{"grade", character.spiritualRoot.grade},
            {"currentValue", character.spiritualRoot.currentValue},
            {"neutral", character.spiritualRoot.neutral},
            {"elementalLeanings", character.spiritualRoot.elementalLeanings}}},
        {"techniqueMastery", techniqueMastery},
        {"attributeCreationXp", character.attributeCreationXp},
        {"affinityCreationXp", character.affinityCreationXp},
        {"customTechniques", customTechniques},
        {"rootMutationCount", character.rootMutationCount},
        {"divineSenseCurrent", character.divineSense.current},
        {"divineSenseMaximum", character.divineSense.maximum},
        {"currentPhysicalStamina", character.currentPhysicalStamina},
        {"spouseId", character.spouseId}, {"childIds", character.childIds},
        {"utilityProficiency", character.utilityProficiency},
        {"willPercent", character.willPercent},
        {"combatStyles", combatStyles},
        {"injuries", injuries},
        {"ailments", ailments},
        {"cultivation", {{"realmId", character.cultivation.realmId},
            {"realmStage", character.cultivation.realmStage},
            {"realmRank", character.cultivation.realmRank},
            {"qiRecoveryGrade", character.cultivation.qiRecoveryGrade},
            {"qiRecoveryValue", character.cultivation.qiRecoveryValue},
            {"qiRecoveryExperience", character.cultivation.qiRecoveryExperience},
            {"currentQi", character.cultivation.currentQi},
            {"baseMaximumQi", character.cultivation.baseMaximumQi},
            {"maximumQi", character.cultivation.maximumQi},
            {"maximumQiSyncValue", character.cultivation.maximumQiSyncValue},
            {"meridianMultiplier", character.cultivation.meridianMultiplier},
            {"qiExperience", character.cultivation.qiExperience},
            {"qiRecoveryPerDay", character.cultivation.qiRecoveryPerDay},
            {"breakthroughProgress", character.cultivation.breakthroughProgress},
            {"lastBreakthroughQiCost", character.cultivation.lastBreakthroughQiCost},
            {"breakthroughDifficulty", character.cultivation.breakthroughDifficulty},
            {"pendingBreakthroughReduction", character.cultivation.pendingBreakthroughReduction},
            {"breakthroughEncounterPhase", character.cultivation.breakthroughEncounterPhase},
            {"breakthroughEncounterRealmId", character.cultivation.breakthroughEncounterRealmId},
            {"breakthroughEncounterStageId", character.cultivation.breakthroughEncounterStageId},
            {"breakthroughEncounterCost", character.cultivation.breakthroughEncounterCost},
            {"pendingActionLockTurns", character.cultivation.pendingActionLockTurns},
            {"methods", methods}}},
        {"inventory", toJson(character.inventory)},
        {"anatomy", anatomy},
        {"ancestry", toJson(character.ancestry)},
        {"society", toJson(character.society)},
        {"learnedCombatSkills", character.learnedCombatSkills},
        {"selectedTravelSkillId", character.selectedTravelSkillId},
        {"rememberedKnowledge", character.rememberedKnowledge},
        {"bloodLossByPart", character.bloodState.bloodLossByPart},
        {"toxinsByPart", character.bloodState.toxinsByPart},
        {"medicineContribution", character.medicineContribution},
        {"bloodTickCarryHours", character.bloodTickCarryHours},
        {"bloodHarvested", character.bloodHarvested},
        {"legacyCount", character.legacyCount}
    };
}

core::Character characterFromJson(const json& source) {
    core::Character character;
    character.name = source.value("name", std::string{"New Cultivator"});
    character.raceId = source.value("raceId", std::string{});
    character.raceName = source.value("raceName", std::string{});
    character.subraceId = source.value("subraceId", std::string{});
    character.subraceName = source.value("subraceName", std::string{});
    character.backgroundId = source.value("backgroundId", std::string{});
    character.backgroundName = source.value("backgroundName", std::string{});
    character.history = source.value("history", std::string{});
    character.familyId = source.value("familyId", std::string{});
    character.lifeStage = source.value("lifeStage", std::string{"adult"});
    character.age = source.value("age", 18);
    character.elapsedDaysInYear = source.value("elapsedDaysInYear", 0);
    character.lifespanYears = source.value("lifespanYears", 80);
    character.maximumLifespan = source.value("maximumLifespan", character.lifespanYears);
    character.rerollsRemaining = source.value("rerollsRemaining", 0);
    character.spiritStones = std::max(0, source.value("spiritStones", 0));
    character.goldCoins = std::max(0, source.value("goldCoins", 0));
    character.fame = std::max(0, source.value("fame", 0));
    character.notoriety = std::max(0, source.value("notoriety", 0));
    character.cookingExperience =
        std::max(0.0, source.value("cookingExperience", 0.0));
    character.activeBuffs.clear();
    if (source.contains("activeBuffs")) {
        for (const auto& buffJson : source.at("activeBuffs")) {
            core::BuffState buff;
            buff.id = buffJson.value("id", std::string{});
            buff.name = buffJson.value("name", std::string{});
            buff.hoursRemaining = std::max(0.0, buffJson.value("hoursRemaining", 0.0));
            buff.cultivationMultiplier =
                std::max(0.05, buffJson.value("cultivationMultiplier", 1.0));
            buff.sleepRecoveryBonus =
                std::max(0.0, buffJson.value("sleepRecoveryBonus", 0.0));
            buff.hungerRateMultiplier =
                std::clamp(buffJson.value("hungerRateMultiplier", 1.0), 0.05, 3.0);
            if (!buff.id.empty() && buff.hoursRemaining > 0.0)
                character.activeBuffs.push_back(std::move(buff));
        }
    }
    if (source.contains("needs")) character.needs = needsFromJson(source.at("needs"));
    character.movementMultiplier = source.value("movementMultiplier", 1.0);
    if (source.contains("attributes")) {
        for (const auto& [id, attributeJson] : source.at("attributes").items())
            character.attributes[id] = attributeFromJson(attributeJson);
    }
    if (source.contains("cultivationMethodAttributeValues")) {
        for (const auto& [methodId, values] : source.at("cultivationMethodAttributeValues").items())
            character.cultivationMethodAttributeValues[methodId] =
                values.get<std::unordered_map<std::string, double>>();
    }
    if (source.contains("affinities")) {
        for (const auto& [id, affinityJson] : source.at("affinities").items())
            character.affinities[id] = affinityFromJson(affinityJson);
    }
    if (source.contains("lawComprehension"))
        character.lawComprehension =
            source.at("lawComprehension").get<std::unordered_map<std::string, double>>();
    if (source.contains("environmentAttunements"))
        character.environmentAttunements = source.at("environmentAttunements")
            .get<std::unordered_map<std::string, double>>();
    if (source.contains("spiritualRoot")) {
        const auto& root = source.at("spiritualRoot");
        character.spiritualRoot.grade = root.value("grade", std::string{"C"});
        character.spiritualRoot.currentValue = root.value("currentValue", 0.0);
        character.spiritualRoot.neutral = root.value("neutral", true);
        if (root.contains("elementalLeanings"))
            character.spiritualRoot.elementalLeanings = root.at("elementalLeanings").get<std::vector<std::string>>();
    }
    if (source.contains("cultivation")) {
        const auto& cultivation = source.at("cultivation");
        character.cultivation.realmId = cultivation.value("realmId", std::string{"mortal_body_tempering"});
        character.cultivation.realmStage = cultivation.value("realmStage", 0);
        character.cultivation.realmRank = cultivation.value("realmRank", 0);
        character.cultivation.qiRecoveryGrade =
            cultivation.value("qiRecoveryGrade", std::string{"C"});
        character.cultivation.qiRecoveryValue = cultivation.value("qiRecoveryValue", 5.0);
        character.cultivation.qiRecoveryExperience =
            cultivation.value("qiRecoveryExperience", 0.0);
        character.cultivation.currentQi = cultivation.value("currentQi", 0.0);
        character.cultivation.baseMaximumQi =
            cultivation.value("baseMaximumQi", cultivation.value("maximumQi", 1.0));
        character.cultivation.maximumQi = cultivation.value("maximumQi", 1.0);
        character.cultivation.maximumQiSyncValue =
            cultivation.value("maximumQiSyncValue", character.cultivation.maximumQi);
        character.cultivation.meridianMultiplier =
            cultivation.value("meridianMultiplier", 1.0);
        character.cultivation.qiExperience = cultivation.value("qiExperience", 0.0);
        character.cultivation.qiRecoveryPerDay = cultivation.value("qiRecoveryPerDay", 0.0);
        character.cultivation.breakthroughProgress = cultivation.value("breakthroughProgress", 0.0);
        character.cultivation.lastBreakthroughQiCost = cultivation.value("lastBreakthroughQiCost", 0.0);
        character.cultivation.breakthroughDifficulty = cultivation.value("breakthroughDifficulty", 0.0);
        character.cultivation.pendingBreakthroughReduction =
            cultivation.value("pendingBreakthroughReduction", 0.0);
        character.cultivation.breakthroughEncounterPhase =
            std::clamp(cultivation.value("breakthroughEncounterPhase", 0), 0, 3);
        character.cultivation.breakthroughEncounterRealmId =
            cultivation.value("breakthroughEncounterRealmId", std::string{});
        character.cultivation.breakthroughEncounterStageId =
            cultivation.value("breakthroughEncounterStageId", std::string{});
        character.cultivation.breakthroughEncounterCost =
            std::max(0.0, cultivation.value("breakthroughEncounterCost", 0.0));
        character.cultivation.pendingActionLockTurns =
            std::max(0, cultivation.value("pendingActionLockTurns", 0));
        if (cultivation.contains("methods")) {
            for (const auto& methodJson : cultivation.at("methods"))
                character.cultivation.methods.push_back(methodFromJson(methodJson));
        }
    }
    if (source.contains("inventory")) character.inventory = inventoryFromJson(source.at("inventory"));
    if (source.contains("anatomy")) {
        for (const auto& [id, nodeJson] : source.at("anatomy").items())
            character.anatomy.nodes[id] = anatomyNodeFromJson(nodeJson);
    }
    if (source.contains("ancestry")) character.ancestry = ancestryFromJson(source.at("ancestry"));
    if (source.contains("society")) character.society = socialFromJson(source.at("society"));
    if (source.contains("learnedCombatSkills"))
        character.learnedCombatSkills = source.at("learnedCombatSkills").get<std::vector<std::string>>();
    character.selectedTravelSkillId =
        source.value("selectedTravelSkillId", std::string{});
    if (source.contains("techniqueMastery")) {
        for (const auto& [id, masteryJson] : source.at("techniqueMastery").items()) {
            auto mastery = techniqueMasteryFromJson(masteryJson);
            if (mastery.techniqueId.empty()) mastery.techniqueId = id;
            character.techniqueMastery[id] = std::move(mastery);
        }
    }
    if (source.contains("attributeCreationXp"))
        character.attributeCreationXp = source.at("attributeCreationXp")
            .get<std::unordered_map<std::string, double>>();
    if (source.contains("affinityCreationXp"))
        character.affinityCreationXp = source.at("affinityCreationXp")
            .get<std::unordered_map<std::string, double>>();
    if (source.contains("customTechniques")) {
        for (const auto& techniqueJson : source.at("customTechniques"))
            character.customTechniques.push_back(customTechniqueFromJson(techniqueJson));
    }
    character.rootMutationCount = std::max(0, source.value("rootMutationCount", 0));
    character.divineSense.current = source.value("divineSenseCurrent", 10.0);
    character.divineSense.maximum = source.value("divineSenseMaximum", 10.0);
    character.currentPhysicalStamina = source.value("currentPhysicalStamina", -1.0);
    character.spouseId = source.value("spouseId", std::string{});
    if (source.contains("childIds"))
        character.childIds = source.at("childIds").get<std::vector<std::string>>();
    if (source.contains("utilityProficiency"))
        character.utilityProficiency = source.at("utilityProficiency")
            .get<std::unordered_map<std::string, double>>();
    if (source.contains("willPercent"))
        character.willPercent =
            source.at("willPercent").get<std::unordered_map<std::string, int>>();
    if (source.contains("combatStyles")) {
        for (const auto& [id, styleJson] : source.at("combatStyles").items()) {
            core::CombatStyleState style;
            style.styleId = styleJson.value("styleId", id);
            style.experience = std::max(0.0, styleJson.value("experience", 0.0));
            style.level = std::max(0, styleJson.value("level", 0));
            style.trainingHours = std::max(0, styleJson.value("trainingHours", 0));
            character.combatStyles[id] = std::move(style);
        }
    }
    if (source.contains("injuries")) {
        for (const auto& injuryJson : source.at("injuries"))
            character.injuries.push_back(injuryFromJson(injuryJson));
    }
    if (source.contains("ailments")) {
        for (const auto& ailmentJson : source.at("ailments"))
            character.ailments.push_back(ailmentFromJson(ailmentJson));
    }
    if (source.contains("rememberedKnowledge"))
        character.rememberedKnowledge = source.at("rememberedKnowledge").get<std::vector<std::string>>();
    character.legacyCount = std::max(0, source.value("legacyCount", 0));
    if (source.contains("bloodLossByPart") && source.at("bloodLossByPart").is_object())
        character.bloodState.bloodLossByPart = source.at("bloodLossByPart")
            .get<std::unordered_map<std::string, double>>();
    if (source.contains("toxinsByPart") && source.at("toxinsByPart").is_object())
        character.bloodState.toxinsByPart = source.at("toxinsByPart")
            .get<std::unordered_map<std::string, std::unordered_map<std::string, double>>>();
    if (source.contains("medicineContribution") && source.at("medicineContribution").is_object())
        character.medicineContribution = source.at("medicineContribution")
            .get<std::unordered_map<std::string, double>>();
    character.bloodTickCarryHours = std::max(0.0, source.value("bloodTickCarryHours", 0.0));
    character.bloodHarvested = source.value("bloodHarvested", false);
    // Load-time blood normalization (v56): every deserialized character gets
    // the blood pool at full if absent (existing saves default to full).
    if (!character.anatomy.nodes.empty() && !character.anatomy.nodes.contains("blood")) {
        core::AnatomyNodeState blood;
        blood.id = "blood"; blood.name = "Blood"; blood.category = "blood";
        blood.weight = 0.0; blood.baseHealth = 100.0; blood.healthGrowthRate = 0.004;
        blood.vitality = 0.0; blood.vitalityDefined = true; blood.bloodNode = true;
        blood.secondary = true; blood.healthPool = true; blood.targetable = false;
        blood.defenseAllocation = 0.0;
        blood.integrity = blood.baseHealth; blood.maximumIntegrity = blood.baseHealth;
        character.anatomy.nodes.emplace(blood.id, std::move(blood));
    }
    // Reconcile the cached effective cap with base x live Meridian multiplier
    // after anatomy and injuries are fully loaded.
    refreshEffectiveMaximumQi(character, false);
    return character;
}

json toJson(const core::Npc& npc) {
    return {{"persistentId", npc.persistentId}, {"settlementId", npc.settlementId},
            {"occupation", npc.occupation}, {"craftingDomains", npc.craftingDomains},
            {"teachingKnowledgeLists", npc.teachingKnowledgeLists},
            {"combatStyleLevels", npc.combatStyleLevels},
            {"fightingGroup", npc.fightingGroup}, {"combatAiTier", npc.combatAiTier},
            {"realmTier", npc.realmTier},
            {"offeredActivityIds", npc.offeredActivityIds},
            {"workplaceId", npc.workplaceId},
            {"homeId", npc.homeId}, {"dialogue", npc.dialogue},
            {"workStartHour", npc.workStartHour}, {"workEndHour", npc.workEndHour},
            {"jobId", npc.jobId}, {"jobType", npc.jobType},
            {"dailyWage", npc.dailyWage}, {"jobHiredDay", npc.jobHiredDay},
            {"jobLastPaidDay", npc.jobLastPaidDay},
            {"jobStanding", npc.jobStanding}, {"jobSeeking", npc.jobSeeking},
            {"currentLocationId", npc.currentLocationId},
            {"lifeStage", npc.lifeStage},
            {"elapsedDaysInYear", npc.elapsedDaysInYear}, {"rememberedEvents", npc.rememberedEvents},
            {"detailedSimulation", npc.detailedSimulation}, {"alive", npc.alive},
            {"spouseId", npc.spouseId}, {"fatherId", npc.fatherId},
            {"motherId", npc.motherId}, {"goal", npc.goal},
            {"drive", npc.drive}, {"exhaustionStrikes", npc.exhaustionStrikes},
            {"lastStrikeDay", npc.lastStrikeDay},
            {"purchasesToday", npc.purchasesToday}, {"purchasesDay", npc.purchasesDay},
            {"lastCharmDay", npc.lastCharmDay},
            {"courtship", npc.courtship}, {"lastCourtDay", npc.lastCourtDay},
            {"request", {{"active", npc.request.active},
                {"accepted", npc.request.accepted}, {"id", npc.request.id},
                {"kind", npc.request.kind}, {"itemId", npc.request.itemId},
                {"quantity", npc.request.quantity}, {"text", npc.request.text},
                {"offeredDay", npc.request.offeredDay},
                {"expiresDay", npc.request.expiresDay},
                {"rewardFavor", npc.request.rewardFavor},
                {"rewardGold", npc.request.rewardGold},
                {"targetNpcId", npc.request.targetNpcId}}},
            {"plan", {{"goal", npc.plan.goal}, {"steps", [&npc] {
                json steps = json::array();
                for (const auto& step : npc.plan.steps)
                    steps.push_back({{"action", step.action}, {"targetId", step.targetId},
                        {"dueDay", step.dueDay}, {"dueHour", step.dueHour}});
                return steps;
            }()}, {"current", npc.plan.current}, {"createdDay", npc.plan.createdDay},
                {"reason", npc.plan.reason}}},
            {"knownFacts", [&npc] {
                json facts = json::array();
                for (const auto& fact : npc.knownFacts)
                    facts.push_back({{"id", fact.id}, {"subjectId", fact.subjectId},
                        {"text", fact.text}, {"learnedDay", fact.learnedDay},
                        {"confidence", fact.confidence}, {"sentiment", fact.sentiment},
                        {"sourceIds", fact.sourceIds}});
                return facts;
            }()},
            {"larder", npc.larder},
            {"mentorId", npc.mentorId},
            {"apprenticeIds", npc.apprenticeIds},
            {"courtshipTargetId", npc.courtshipTargetId},
            {"npcCourtship", npc.npcCourtship},
            {"lastSocialDay", npc.lastSocialDay},
            {"socialVenueId", npc.socialVenueId},
            {"lastMealDay", npc.lastMealDay},
            {"character", toJson(npc.character)}};
}

core::Npc npcFromJson(const json& source) {
    core::Npc npc;
    npc.persistentId = source.value("persistentId", std::string{});
    npc.settlementId = source.value("settlementId", std::string{});
    npc.occupation = source.value("occupation", std::string{});
    if (source.contains("craftingDomains"))
        npc.craftingDomains = source.at("craftingDomains").get<std::vector<std::string>>();
    if (source.contains("teachingKnowledgeLists"))
        npc.teachingKnowledgeLists = source.at("teachingKnowledgeLists")
            .get<std::vector<std::string>>();
    if (source.contains("combatStyleLevels"))
        npc.combatStyleLevels = source.at("combatStyleLevels")
            .get<std::unordered_map<std::string, int>>();
    npc.fightingGroup = source.value("fightingGroup", std::string{});
    npc.combatAiTier = source.value("combatAiTier", std::string{"trained"});
    npc.realmTier = source.value("realmTier", 0);
    if (source.contains("offeredActivityIds"))
        npc.offeredActivityIds = source.at("offeredActivityIds")
            .get<std::vector<std::string>>();
    npc.workplaceId = source.value("workplaceId", std::string{});
    npc.homeId = source.value("homeId", std::string{});
    npc.dialogue = source.value("dialogue", std::string{});
    npc.workStartHour = source.value("workStartHour", 8);
    npc.workEndHour = source.value("workEndHour", 20);
    npc.jobId = source.value("jobId", std::string{});
    npc.jobType = source.value("jobType", std::string{});
    npc.dailyWage = source.value("dailyWage", 0);
    npc.jobHiredDay = source.value("jobHiredDay", 0LL);
    npc.jobLastPaidDay = source.value("jobLastPaidDay", -1LL);
    npc.jobStanding = source.value("jobStanding", 50);
    npc.jobSeeking = source.value("jobSeeking", false);
    npc.currentLocationId = source.value("currentLocationId", std::string{});
    npc.lifeStage = source.value("lifeStage", std::string{"adult"});
    npc.elapsedDaysInYear = source.value("elapsedDaysInYear", 0);
    if (source.contains("rememberedEvents"))
        npc.rememberedEvents = source.at("rememberedEvents").get<std::vector<std::string>>();
    npc.detailedSimulation = source.value("detailedSimulation", false);
    npc.alive = source.value("alive", true);
    npc.spouseId = source.value("spouseId", std::string{});
    npc.fatherId = source.value("fatherId", std::string{});
    npc.motherId = source.value("motherId", std::string{});
    npc.goal = source.value("goal", std::string{});
    npc.drive = source.value("drive", std::string{});
    npc.exhaustionStrikes = source.value("exhaustionStrikes", 0);
    npc.lastStrikeDay = source.value("lastStrikeDay", -1LL);
    npc.purchasesToday = source.value("purchasesToday", 0);
    npc.purchasesDay = source.value("purchasesDay", -1LL);
    npc.lastCharmDay = source.value("lastCharmDay", -1LL);
    npc.courtship = std::max(0, source.value("courtship", 0));
    npc.lastCourtDay = source.value("lastCourtDay", -1LL);
    if (source.contains("request")) {
        const auto& requestJson = source.at("request");
        npc.request.active = requestJson.value("active", false);
        npc.request.accepted = requestJson.value("accepted", false);
        npc.request.id = requestJson.value("id", std::string{});
        npc.request.kind = requestJson.value("kind", std::string{});
        npc.request.itemId = requestJson.value("itemId", std::string{});
        npc.request.quantity = requestJson.value("quantity", 0);
        npc.request.text = requestJson.value("text", std::string{});
        npc.request.offeredDay = requestJson.value("offeredDay", 0LL);
        npc.request.expiresDay = requestJson.value("expiresDay", 0LL);
        npc.request.rewardFavor = requestJson.value("rewardFavor", 0);
        npc.request.rewardGold = requestJson.value("rewardGold", 0);
        npc.request.targetNpcId = requestJson.value("targetNpcId", std::string{});
    }
    if (source.contains("plan")) {
        const auto& planJson = source.at("plan");
        npc.plan.goal = planJson.value("goal", std::string{});
        if (planJson.contains("steps")) {
            for (const auto& stepJson : planJson.at("steps")) {
                core::NpcPlanStep step;
                step.action = stepJson.value("action", std::string{});
                step.targetId = stepJson.value("targetId", std::string{});
                step.dueDay = stepJson.value("dueDay", 0LL);
                step.dueHour = stepJson.value("dueHour", 0);
                npc.plan.steps.push_back(std::move(step));
            }
        }
        npc.plan.current = static_cast<std::size_t>(
            std::max(0, planJson.value("current", 0)));
        npc.plan.createdDay = planJson.value("createdDay", 0LL);
        npc.plan.reason = planJson.value("reason", std::string{});
    }
    if (source.contains("knownFacts")) {
        for (const auto& factJson : source.at("knownFacts")) {
            core::KnownFact fact;
            fact.id = factJson.value("id", std::string{});
            fact.subjectId = factJson.value("subjectId", std::string{});
            fact.text = factJson.value("text", std::string{});
            fact.learnedDay = factJson.value("learnedDay", 0LL);
            fact.confidence = std::clamp(factJson.value("confidence", 1.0), 0.0, 1.0);
            fact.sentiment = factJson.value("sentiment", 0);
            if (factJson.contains("sourceIds"))
                fact.sourceIds = factJson.at("sourceIds")
                    .get<std::vector<std::string>>();
            npc.knownFacts.push_back(std::move(fact));
        }
    }
    npc.larder = std::max(0, source.value("larder", 0));
    npc.mentorId = source.value("mentorId", std::string{});
    if (source.contains("apprenticeIds"))
        npc.apprenticeIds = source.at("apprenticeIds").get<std::vector<std::string>>();
    npc.courtshipTargetId = source.value("courtshipTargetId", std::string{});
    npc.npcCourtship = std::max(0, source.value("npcCourtship", 0));
    npc.lastSocialDay = source.value("lastSocialDay", -1LL);
    npc.socialVenueId = source.value("socialVenueId", std::string{});
    npc.lastMealDay = source.value("lastMealDay", -1LL);
    if (source.contains("character")) npc.character = characterFromJson(source.at("character"));
    return npc;
}

json marketToJson(const core::TownMarketState& market) {
    json categories = json::object();
    for (const auto& [category, state] : market.categories) {
        categories[category] = {{"supply", state.supply}, {"demand", state.demand},
            {"pressure", state.pressure}};
    }
    json history = json::array();
    for (const auto& point : market.history)
        history.push_back({{"day", point.day}, {"category", point.category},
            {"index", point.index}});
    return {{"categories", categories}, {"itemPressure", market.itemPressure},
        {"history", history}, {"lastDecayDay", market.lastDecayDay}};
}

core::TownMarketState marketFromJson(const json& source) {
    core::TownMarketState market;
    if (source.contains("categories") && source.at("categories").is_object()) {
        for (const auto& [category, state] : source.at("categories").items()) {
            if (!state.is_object()) continue;
            core::MarketCategoryState entry;
            entry.supply = state.value("supply", 1.0);
            entry.demand = state.value("demand", 1.0);
            entry.pressure = state.value("pressure", 1.0);
            market.categories[category] = entry;
        }
    }
    if (source.contains("itemPressure") && source.at("itemPressure").is_object())
        for (const auto& [itemId, value] : source.at("itemPressure").items())
            if (value.is_number()) market.itemPressure[itemId] = value.get<double>();
    if (source.contains("history") && source.at("history").is_array()) {
        for (const auto& point : source.at("history")) {
            if (!point.is_object()) continue;
            core::MarketHistoryPoint entry;
            entry.day = point.value("day", 0LL);
            entry.category = point.value("category", std::string{});
            entry.index = point.value("index", 1.0);
            market.history.push_back(std::move(entry));
        }
    }
    market.lastDecayDay = source.value("lastDecayDay", 0LL);
    return market;
}

json toJson(const core::CaravanState& caravan) {
    json cargo = json::array();
    for (const auto& entry : caravan.cargo)
        cargo.push_back({{"itemId", entry.itemId}, {"quantity", entry.quantity}});
    return {{"id", caravan.id}, {"originTownId", caravan.originTownId},
        {"destinationTownId", caravan.destinationTownId},
        {"departDay", caravan.departDay}, {"arriveDay", caravan.arriveDay},
        {"status", caravan.status}, {"cargo", cargo}};
}

core::CaravanState caravanFromJson(const json& source) {
    core::CaravanState caravan;
    caravan.id = source.value("id", std::string{});
    caravan.originTownId = source.value("originTownId", std::string{});
    caravan.destinationTownId = source.value("destinationTownId", std::string{});
    caravan.departDay = source.value("departDay", 0LL);
    caravan.arriveDay = source.value("arriveDay", 0LL);
    caravan.status = source.value("status", std::string{"traveling"});
    if (source.contains("cargo") && source.at("cargo").is_array()) {
        for (const auto& entry : source.at("cargo")) {
            if (!entry.is_object()) continue;
            core::CaravanCargo cargo;
            cargo.itemId = entry.value("itemId", std::string{});
            cargo.quantity = std::max(0, entry.value("quantity", 0));
            if (!cargo.itemId.empty() && cargo.quantity > 0)
                caravan.cargo.push_back(std::move(cargo));
        }
    }
    return caravan;
}

json toJson(const core::BuyOrderState& order) {
    return {{"id", order.id}, {"townId", order.townId},
        {"issuerNpcId", order.issuerNpcId}, {"issuerOrgId", order.issuerOrgId},
        {"category", order.category}, {"itemId", order.itemId},
        {"quantity", order.quantity}, {"remaining", order.remaining},
        {"unitPrice", order.unitPrice}, {"currency", core::currencyId(order.currency)},
        {"expiresDay", order.expiresDay}, {"fulfilled", order.fulfilled},
        {"expired", order.expired}};
}

core::BuyOrderState buyOrderFromJson(const json& source) {
    core::BuyOrderState order;
    order.id = source.value("id", std::string{});
    order.townId = source.value("townId", std::string{});
    order.issuerNpcId = source.value("issuerNpcId", std::string{});
    order.issuerOrgId = source.value("issuerOrgId", std::string{});
    order.category = source.value("category", std::string{});
    order.itemId = source.value("itemId", std::string{});
    order.quantity = std::max(0, source.value("quantity", 0));
    order.remaining = std::max(0, source.value("remaining", 0));
    order.unitPrice = std::max(0, source.value("unitPrice", 0));
    order.currency = core::currencyFromId(source.value("currency", std::string{"gold"}));
    order.expiresDay = source.value("expiresDay", 0LL);
    order.fulfilled = source.value("fulfilled", false);
    order.expired = source.value("expired", false);
    return order;
}

json toJson(const core::AuctionListingState& listing) {
    return {{"id", listing.id}, {"townId", listing.townId},
        {"sellerId", listing.sellerId}, {"itemId", listing.itemId},
        {"quantity", listing.quantity}, {"minimumBid", listing.minimumBid},
        {"currentBid", listing.currentBid}, {"currentBidderId", listing.currentBidderId},
        {"closeDay", listing.closeDay}, {"sold", listing.sold},
        {"settled", listing.settled}, {"instanceId", listing.instanceId}};
}

core::AuctionListingState auctionFromJson(const json& source) {
    core::AuctionListingState listing;
    listing.id = source.value("id", std::string{});
    listing.townId = source.value("townId", std::string{});
    listing.sellerId = source.value("sellerId", std::string{});
    listing.itemId = source.value("itemId", std::string{});
    listing.quantity = std::max(0, source.value("quantity", 0));
    listing.minimumBid = std::max(0, source.value("minimumBid", 0));
    listing.currentBid = std::max(0, source.value("currentBid", 0));
    listing.currentBidderId = source.value("currentBidderId", std::string{});
    listing.closeDay = source.value("closeDay", 0LL);
    listing.sold = source.value("sold", false);
    listing.settled = source.value("settled", false);
    listing.instanceId = source.value("instanceId", std::string{});
    return listing;
}

json toJson(const core::QuestBoardOffer& offer) {
    return {{"id", offer.id}, {"templateId", offer.templateId}, {"townId", offer.townId},
        {"giverNpcId", offer.giverNpcId}, {"postedDay", offer.postedDay},
        {"expiresDay", offer.expiresDay}, {"accepted", offer.accepted}};
}

core::QuestBoardOffer questOfferFromJson(const json& source) {
    core::QuestBoardOffer offer;
    offer.id = source.value("id", std::string{});
    offer.templateId = source.value("templateId", std::string{});
    offer.townId = source.value("townId", std::string{});
    offer.giverNpcId = source.value("giverNpcId", std::string{});
    offer.postedDay = source.value("postedDay", 0LL);
    offer.expiresDay = source.value("expiresDay", 0LL);
    offer.accepted = source.value("accepted", false);
    return offer;
}

json toJson(const core::DynamicQuestState& quest) {
    return {{"instanceId", quest.instanceId}, {"templateId", quest.templateId},
        {"name", quest.name}, {"description", quest.description}, {"townId", quest.townId},
        {"giverNpcId", quest.giverNpcId}, {"objectiveType", quest.objectiveType},
        {"targetId", quest.targetId}, {"requiredCount", quest.requiredCount},
        {"progress", quest.progress}, {"stage", quest.stage},
        {"acceptedDay", quest.acceptedDay}, {"expiresDay", quest.expiresDay},
        {"rewardGold", quest.rewardGold}, {"rewardFavor", quest.rewardFavor},
        {"favorNpcId", quest.favorNpcId}, {"rewardKitId", quest.rewardKitId},
        {"chainNextTemplateId", quest.chainNextTemplateId},
        {"chainNextNpcId", quest.chainNextNpcId},
        {"expiryFavorPenalty", quest.expiryFavorPenalty},
        {"rewardGranted", quest.rewardGranted}, {"expiryApplied", quest.expiryApplied}};
}

core::DynamicQuestState dynamicQuestFromJson(const json& source) {
    core::DynamicQuestState quest;
    quest.instanceId = source.value("instanceId", std::string{});
    quest.templateId = source.value("templateId", std::string{});
    quest.name = source.value("name", std::string{});
    quest.description = source.value("description", std::string{});
    quest.townId = source.value("townId", std::string{});
    quest.giverNpcId = source.value("giverNpcId", std::string{});
    quest.objectiveType = source.value("objectiveType", std::string{});
    quest.targetId = source.value("targetId", std::string{});
    quest.requiredCount = std::max(1, source.value("requiredCount", 1));
    quest.progress = std::max(0, source.value("progress", 0));
    quest.stage = source.value("stage", 1);
    quest.acceptedDay = source.value("acceptedDay", 0LL);
    quest.expiresDay = source.value("expiresDay", 0LL);
    quest.rewardGold = std::max(0, source.value("rewardGold", 0));
    quest.rewardFavor = source.value("rewardFavor", 0);
    quest.favorNpcId = source.value("favorNpcId", std::string{});
    quest.rewardKitId = source.value("rewardKitId", std::string{});
    quest.chainNextTemplateId = source.value("chainNextTemplateId", std::string{});
    quest.chainNextNpcId = source.value("chainNextNpcId", std::string{});
    quest.expiryFavorPenalty = std::max(0, source.value("expiryFavorPenalty", 0));
    quest.rewardGranted = source.value("rewardGranted", false);
    quest.expiryApplied = source.value("expiryApplied", false);
    return quest;
}

json toJson(const core::NpcLoadoutState& state) {
    return {{"actorId", state.actorId}, {"budgetId", state.budgetId},
        {"seed", state.seed}, {"revision", state.revision},
        {"generatedDay", state.generatedDay}, {"pinnedItemIds", state.pinnedItemIds},
        {"signatureItemIds", state.signatureItemIds},
        {"uniformProfileId", state.uniformProfileId}};
}

core::NpcLoadoutState npcLoadoutFromJson(const json& source) {
    core::NpcLoadoutState state;
    state.actorId = source.value("actorId", std::string{});
    state.budgetId = source.value("budgetId", std::string{});
    state.seed = source.value("seed", std::uint64_t{0});
    state.revision = source.value("revision", 0);
    state.generatedDay = source.value("generatedDay", 0LL);
    if (source.contains("pinnedItemIds"))
        state.pinnedItemIds = source.at("pinnedItemIds").get<std::vector<std::string>>();
    if (source.contains("signatureItemIds"))
        state.signatureItemIds = source.at("signatureItemIds").get<std::vector<std::string>>();
    state.uniformProfileId = source.value("uniformProfileId", std::string{});
    return state;
}

json toJson(const core::NpcObservationState& state) {
    return {{"actorId", state.actorId}, {"observedDay", state.observedDay},
        {"tier", state.tier}, {"revision", state.revision},
        {"facts", state.facts}, {"observedItemIds", state.observedItemIds},
        {"observedTechniqueIds", state.observedTechniqueIds}};
}

core::NpcObservationState npcObservationFromJson(const json& source) {
    core::NpcObservationState state;
    state.actorId = source.value("actorId", std::string{});
    state.observedDay = source.value("observedDay", 0LL);
    state.tier = source.value("tier", 0);
    state.revision = source.value("revision", 0);
    if (source.contains("facts"))
        state.facts = source.at("facts").get<std::vector<std::string>>();
    if (source.contains("observedItemIds"))
        state.observedItemIds = source.at("observedItemIds").get<std::vector<std::string>>();
    if (source.contains("observedTechniqueIds"))
        state.observedTechniqueIds = source.at("observedTechniqueIds").get<std::vector<std::string>>();
    return state;
}

json toJson(const core::UiScreenFilterState& state) {
    return {{"search", state.search}, {"category", state.category},
        {"band", state.band}, {"sort", state.sort},
        {"sortAscending", state.sortAscending}};
}

core::UiScreenFilterState uiFilterFromJson(const json& source) {
    core::UiScreenFilterState state;
    state.search = source.value("search", std::string{});
    state.category = source.value("category", std::string{});
    state.band = source.value("band", std::string{});
    state.sort = source.value("sort", 0);
    state.sortAscending = source.value("sortAscending", true);
    return state;
}
}

bool SaveManager::save(const core::GameState& state, const std::string& path, std::string& error) {
    try {
        json npcs = json::array();
        for (const auto& npc : state.world.npcs) npcs.push_back(toJson(npc));
        json townStock = json::object();
        for (const auto& [townId, stock] : state.townStock) townStock[townId] = stock;
        json townAssortments = json::object();
        for (const auto& [townId, buildings] : state.townAssortments) {
            json townJson = json::object();
            for (const auto& [buildingId, snapshot] : buildings) {
                townJson[buildingId] = {
                    {"restockEpoch", snapshot.restockEpoch},
                    {"generatedDay", snapshot.generatedDay},
                    {"itemIds", snapshot.itemIds}
                };
            }
            townAssortments[townId] = std::move(townJson);
        }
        json townExchange = json::object();
        for (const auto& [townId, exchange] : state.townExchange) {
            townExchange[townId] = {{"spiritStonesAvailable", exchange.spiritStonesAvailable},
                {"goldReserve", exchange.goldReserve}, {"lastRestockDay", exchange.lastRestockDay}};
        }
        json townMarkets = json::object();
        for (const auto& [townId, market] : state.townMarkets)
            townMarkets[townId] = marketToJson(market);
        json caravans = json::array();
        for (const auto& caravan : state.caravans) caravans.push_back(toJson(caravan));
        json buyOrders = json::object();
        for (const auto& [townId, orders] : state.buyOrders) {
            json orderArray = json::array();
            for (const auto& order : orders) orderArray.push_back(toJson(order));
            buyOrders[townId] = std::move(orderArray);
        }
        json auctionListings = json::array();
        for (const auto& listing : state.auctionListings)
            auctionListings.push_back(toJson(listing));
        json questBoards = json::object();
        for (const auto& [townId, board] : state.questBoards) {
            json offers = json::array();
            for (const auto& offer : board.offers) offers.push_back(toJson(offer));
            questBoards[townId] = {{"generatedDay", board.generatedDay},
                {"offers", offers}};
        }
        json dynamicQuests = json::object();
        for (const auto& [id, quest] : state.dynamicQuests)
            dynamicQuests[id] = toJson(quest);
        json npcLoadoutStates = json::object();
        for (const auto& [id, snapshot] : state.npcLoadoutStates)
            npcLoadoutStates[id] = toJson(snapshot);
        json npcObservations = json::object();
        for (const auto& [id, observation] : state.npcObservations)
            npcObservations[id] = toJson(observation);
        json uiFilters = json::object();
        for (const auto& [id, filter] : state.uiFilters)
            uiFilters[id] = toJson(filter);
        json grantedPromotionKits = json::array();
        for (const auto& key : state.grantedPromotionKits)
            grantedPromotionKits.push_back(key);
        json townPulse = json::object();
        for (const auto& [townId, pulse] : state.townPulse) {
            json multipliers = json::object();
            for (const auto& [jobId, multiplier] : pulse.jobPayMultipliers)
                multipliers[jobId] = multiplier;
            townPulse[townId] = {{"postedJobIds", pulse.postedJobIds},
                {"jobPayMultipliers", multipliers},
                {"jobsPostedDay", pulse.jobsPostedDay},
                {"activeEventKind", pulse.activeEventKind},
                {"activeEventMessage", pulse.activeEventMessage},
                {"eventExpiresDay", pulse.eventExpiresDay},
                {"eventSeverity", pulse.eventSeverity},
                {"completedGuardShifts", pulse.completedGuardShifts},
                {"weatherKind", pulse.weatherKind},
                {"banditSuppressedUntilDay", pulse.banditSuppressedUntilDay},
                {"pendingBanditBounties", pulse.pendingBanditBounties},
                {"pendingBeastBounties", pulse.pendingBeastBounties},
                {"deerSuppressedUntilDay", pulse.deerSuppressedUntilDay},
                {"preySuppressedUntilDay", pulse.preySuppressedUntilDay},
                {"playerBounty", pulse.playerBounty},
                {"bountyUntilDay", pulse.bountyUntilDay},
                {"rumorBoard", [&pulse] {
                    json cards = json::array();
                    for (const auto& card : pulse.rumorBoard)
                        cards.push_back({{"id", card.id}, {"text", card.text},
                            {"kind", card.kind}, {"targetId", card.targetId}});
                    return cards;
                }()},
                {"rumorBoardDay", pulse.rumorBoardDay},
                {"rumorListens", pulse.rumorListens},
                {"rumorRoundsBought", pulse.rumorRoundsBought}};
        }
        json organizationTaskPostings = json::object();
        for (const auto& [orgId, taskIds] : state.organizationTaskPostings)
            organizationTaskPostings[orgId] = taskIds;
        json organizationWorld = json::object();
        for (const auto& [orgId, world] : state.organizationWorld) {
            organizationWorld[orgId] = {
                {"project", {{"projectId", world.project.projectId},
                    {"title", world.project.title}, {"kind", world.project.kind},
                    {"startedDay", world.project.startedDay},
                    {"expiresDay", world.project.expiresDay},
                    {"progress", world.project.progress},
                    {"target", world.project.target},
                    {"effectMagnitude", world.project.effectMagnitude},
                    {"effectKind", world.project.effectKind},
                    {"playerEligible", world.project.playerEligible},
                    {"outcome", world.project.outcome}}},
                {"lastProjectDay", world.lastProjectDay},
                {"influenceByTown", world.influenceByTown},
                {"patronNpcId", world.patronNpcId},
                {"internalRivalNpcId", world.internalRivalNpcId},
                {"publicStanding", world.publicStanding},
                {"roleHolders", world.roleHolders},
                {"patronInfluence", world.patronInfluence},
                {"rivalInfluence", world.rivalInfluence},
                {"politicalStability", world.politicalStability},
                {"lastPowerShiftDay", world.lastPowerShiftDay},
                {"lastPoliticalEvent", world.lastPoliticalEvent}};
        }
        json root = {
            {"schemaVersion", SchemaVersion},
            {"rngState", state.rngState},
            {"roadSegmentFromTown", state.roadSegmentFromTown},
            {"roadSegmentToTown", state.roadSegmentToTown},
            {"roadSegmentTraveledMinutes", state.roadSegmentTraveledMinutes},
            {"transit", {{"active", state.transit.active},
                {"fromId", state.transit.fromId}, {"toId", state.transit.toId},
                {"fromKind", state.transit.fromKind}, {"toKind", state.transit.toKind},
                {"townId", state.transit.townId},
                {"finalTownId", state.transit.finalTownId},
                {"routeFromTownId", state.transit.routeFromTownId},
                {"routeStartMinutes", state.transit.routeStartMinutes},
                {"cumulativeMinutes", state.transit.cumulativeMinutes},
                {"totalMinutes", state.transit.totalMinutes},
                {"traveledMinutes", state.transit.traveledMinutes},
                {"encounterCarryHours", state.transit.encounterCarryHours},
                {"travelSkillId", state.transit.travelSkillId}}},
            {"visitedLocationIds", state.visitedLocationIds},
            {"deathPending", state.deathPending},
            {"deathCause", state.deathCause},
            {"pendingHeirId", state.pendingHeirId},
            {"placedTraps", [&state] {
                json traps = json::array();
                for (const auto& trap : state.placedTraps) {
                    traps.push_back({{"locationId", trap.locationId},
                        {"placedDay", trap.placedDay}, {"tier", trap.tier}});
                }
                return traps;
            }()},
            {"worldTemplateId", state.worldTemplateId},
            {"hasCharacter", state.hasCharacter},
            {"masterMode", state.masterMode},
            {"hardcoreMode", state.hardcoreMode},
            {"autoResolveFights", state.autoResolveFights},
            {"showIntentHints", state.showIntentHints},
            {"chronicle", [&state] {
                json entries = json::array();
                for (const auto& entry : state.chronicle)
                    entries.push_back({{"day", entry.day}, {"hour", entry.hour},
                        {"townId", entry.townId}, {"category", entry.category},
                        {"text", entry.text}, {"importance", entry.importance}});
                return entries;
            }()},
            {"witnessPursuit", {{"active", state.witnessPursuit.active},
                {"townId", state.witnessPursuit.townId},
                {"day", state.witnessPursuit.day},
                {"fleeingNpcIds", state.witnessPursuit.fleeingNpcIds}}},
            {"shop", {{"open", state.shop.open}, {"townId", state.shop.townId},
                {"buildingId", state.shop.buildingId}, {"stock", state.shop.stock},
                {"prices", state.shop.prices}, {"goldEarned", state.shop.goldEarned},
                {"supplyPropertyId", state.shop.supplyPropertyId},
                {"autoSupplyEnabled", state.shop.autoSupplyEnabled},
                {"autoSupplyTarget", state.shop.autoSupplyTarget},
                {"lastAutoSupplyDay", state.shop.lastAutoSupplyDay},
                {"autoSuppliedLast", state.shop.autoSuppliedLast}}},
            {"letters", [&state] {
                json entries = json::array();
                for (const auto& letter : state.letters)
                    entries.push_back({{"id", letter.id}, {"npcId", letter.npcId},
                        {"npcName", letter.npcName}, {"topic", letter.topic},
                        {"reply", letter.reply}, {"sentDay", letter.sentDay},
                        {"deliverDay", letter.deliverDay},
                        {"delivered", letter.delivered}, {"read", letter.read},
                        {"attachmentItemId", letter.attachmentItemId},
                        {"attachmentQuantity", letter.attachmentQuantity},
                        {"attachmentClaimed", letter.attachmentClaimed}});
                return entries;
            }()},
            {"techniqueDeck", state.techniqueDeck},
            {"observedTechniques", state.observedTechniques},
            {"encounteredTechniques", state.encounteredTechniques},
            {"townSpace", [&state] {
                json spaces = json::object();
                for (const auto& [townId, space] : state.townSpace) {
                    json doors = json::object();
                    for (const auto& [key, door] : space.doors)
                        doors[key] = {{"open", door.open}, {"broken", door.broken},
                            {"barred", door.barred}, {"alarmTriggered", door.alarmTriggered}};
                    json containers = json::object();
                    for (const auto& [key, container] : space.containers)
                        containers[key] = {{"looted", container.looted},
                            {"opened", container.opened},
                            {"lockLevel", container.lockLevel}};
                    spaces[townId] = {{"doors", doors}, {"containers", containers},
                        {"discoveredRoomIds", space.discoveredRoomIds},
                        {"alarmLevel", space.alarmLevel},
                        {"alarmUntilDay", space.alarmUntilDay},
                        {"trespass", space.trespass},
                        {"trespassBuildingId", space.trespassBuildingId},
                        {"playerGridX", space.playerGridX},
                        {"playerGridY", space.playerGridY},
                        {"currentBuildingId", space.currentBuildingId},
                        {"currentRoomId", space.currentRoomId},
                        {"awareness", space.awareness},
                        {"suspicion", space.suspicion},
                        {"hidden", space.hidden}};
                }
                return spaces;
            }()},
            {"jailedUntilDay", state.jailedUntilDay},
            {"jailTownId", state.jailTownId},
            {"pendingLoot", [&state] {
                json pile = {{"active", state.pendingLoot.active},
                    {"sourceName", state.pendingLoot.sourceName},
                    {"sourceKind", state.pendingLoot.sourceKind},
                    {"townId", state.pendingLoot.townId},
                    {"expiresDay", state.pendingLoot.expiresDay},
                    {"stolen", state.pendingLoot.stolen},
                    {"entries", json::array()}};
                for (const auto& entry : state.pendingLoot.entries) {
                    pile["entries"].push_back({{"entryId", entry.entryId},
                        {"itemId", entry.itemId}, {"quantity", entry.quantity},
                        {"instanceId", entry.instanceId}, {"durability", entry.durability},
                        {"currency", core::currencyId(entry.currency)},
                        {"isCurrency", entry.isCurrency},
                        {"stolen", entry.stolen}});
                }
                return pile;
            }()},
            {"discoveredSites", [&state] {
                json sites = json::array();
                for (const auto& site : state.discoveredSites) {
                    json rooms = json::array();
                    for (const auto& room : site.rooms) {
                        rooms.push_back({{"kind", room.kind},
                            {"enemyProfileId", room.enemyProfileId},
                            {"lootTableId", room.lootTableId},
                            {"inscription", room.inscription},
                            {"cleared", room.cleared}, {"lockLevel", room.lockLevel}});
                    }
                    sites.push_back({{"instanceId", site.instanceId},
                        {"templateId", site.templateId}, {"parentId", site.parentId},
                        {"townId", site.townId}, {"ancient", site.ancient},
                        {"clearedDay", site.clearedDay}, {"rooms", rooms}});
                }
                return sites;
            }()},
            {"activeSiteId", state.activeSiteId},
            {"activeRoomIndex", state.activeRoomIndex},
            {"checkpoint", [&state] {
                json checkpoint = {{"has", state.checkpoint.has}};
                if (state.checkpoint.has) {
                    checkpoint["character"] = toJson(state.checkpoint.character);
                    checkpoint["crafting"] = toJson(state.checkpoint.crafting);
                }
                return checkpoint;
            }()},
            {"verboseCombatLog", state.verboseCombatLog},
            {"hoursIntoDay", state.hoursIntoDay},
            {"activity", toJson(state.activity)},
            {"playerJob", json{{"active", state.playerJob.active},
                {"jobId", state.playerJob.jobId},
                {"townId", state.playerJob.townId},
                {"buildingId", state.playerJob.buildingId},
                {"employerNpcId", state.playerJob.employerNpcId},
                {"jobType", state.playerJob.jobType},
                {"shiftStartHour", state.playerJob.shiftStartHour},
                {"shiftEndHour", state.playerJob.shiftEndHour},
                {"salaryPerShift", state.playerJob.salaryPerShift},
                {"hiredDay", state.playerJob.hiredDay},
                {"lastShiftDay", state.playerJob.lastShiftDay},
                {"missedShifts", state.playerJob.missedShifts},
                {"standing", state.playerJob.standing}}},
            {"dailyJobLastWorked", state.dailyJobLastWorked},
            {"currentTownId", state.currentTownId},
            {"townLastRestockDay", state.townLastRestockDay},
            {"townStock", townStock},
            {"townAssortments", townAssortments},
            {"townExchange", townExchange},
            {"townMarkets", townMarkets},
            {"caravans", caravans},
            {"buyOrders", buyOrders},
            {"auctionListings", auctionListings},
            {"nextMarketId", state.nextMarketId},
            {"questBoards", questBoards},
            {"dynamicQuests", dynamicQuests},
            {"nextQuestInstanceId", state.nextQuestInstanceId},
            {"npcLoadoutStates", npcLoadoutStates},
            {"npcObservations", npcObservations},
            {"gatherPressure", state.gatherPressure},
            {"gatherPressureDay", state.gatherPressureDay},
            {"uiFilters", uiFilters},
            {"grantedPromotionKits", grantedPromotionKits},
            {"townPulse", townPulse},
            {"townTreasury", state.townTreasury},
            {"organizationTaskPostings", organizationTaskPostings},
            {"organizationTasksPostedDay", state.organizationTasksPostedDay},
            {"npcFavor", state.npcFavor},
            {"organizationRelations", state.organizationRelations},
            {"organizationWorld", organizationWorld},
            {"exhaustionStrikes", state.exhaustionStrikes},
            {"serviceKeeperOverrides", state.serviceKeeperOverrides},
            {"currentLocationId", state.currentLocationId},
            {"worldGridX", state.worldGridX},
            {"worldGridY", state.worldGridY},
            {"worldRegionTownId", state.worldRegionTownId},
            {"inLocalArea", state.inLocalArea},
            {"localAreaTownId", state.localAreaTownId},
            {"localAreaX", state.localAreaX},
            {"localAreaY", state.localAreaY},
            {"localAreaBiomeId", state.localAreaBiomeId},
            {"localAreaLayer", state.localAreaLayer},
            {"localPlayerX", state.localPlayerX},
            {"localPlayerY", state.localPlayerY},
            {"wildsPlayerX", state.wildsPlayerX},
            {"wildsPlayerY", state.wildsPlayerY},
            {"wildsPlayerLocationId", state.wildsPlayerLocationId},
            {"backgroundNpcDead", [&state] {
                 json out = json::object();
                 for (const auto& [key, inner] : state.backgroundNpcDead) {
                     json innerJson = json::object();
                     for (const auto& [id, day] : inner) innerJson[id] = day;
                     out[key] = innerJson;
                 }
                 return out;
             }()},
            {"wildBeastKills", [&state] {
                 json out = json::object();
                 for (const auto& [key, inner] : state.wildBeastKills) {
                     json innerJson = json::object();
                     for (const auto& [id, day] : inner) innerJson[id] = day;
                     out[key] = innerJson;
                 }
                 return out;
             }()},
            {"wildernessDirectors", [&state] {
                 json out = json::object();
                 for (const auto& [areaId, director] : state.wildernessDirectors) {
                     out[areaId] = {
                         {"lastSimulatedDay", director.lastSimulatedDay},
                         {"banditPressure", director.banditPressure},
                         {"beastPressure", director.beastPressure},
                         {"travellerTraffic", director.travellerTraffic},
                         {"resourcePressure", director.resourcePressure},
                         {"clearedLairIds", director.clearedLairIds},
                         {"harvestedResourceNodes", director.harvestedResourceNodes}
                     };
                 }
                 return out;
             }()},
            {"fires", [&state] {
                 json out = json::array();
                 for (const auto& fire : state.fires) {
                     json batches = json::array();
                     for (const auto& batch : fire.batches) {
                         batches.push_back({
                             {"id", batch.id}, {"itemId", batch.itemId},
                             {"quantity", batch.quantity},
                             {"placedAtMinutes", batch.placedAtMinutes},
                             {"durationMinutes", batch.durationMinutes},
                             {"resolved", batch.resolved},
                             {"resultItemId", batch.resultItemId},
                             {"resultQuantity", batch.resultQuantity}});
                     }
                     out.push_back({
                         {"id", fire.id}, {"areaKey", fire.areaKey},
                         {"kind", fire.kind}, {"x", fire.x}, {"y", fire.y},
                         {"lit", fire.lit}, {"batches", batches}});
                 }
                 return out;
             }()},
            {"discoveryLastDay", state.discoveryLastDay},
            {"nodeHarvests", state.nodeHarvests},
            {"hiveLevels", state.hiveLevels},
            {"hiveLastTendDay", state.hiveLastTendDay},
            {"farms", [&state] {
                json farms = json::object();
                for (const auto& [key, farm] : state.farms) {
                    json cells = json::array();
                    for (const auto& cell : farm.cells)
                        cells.push_back(farmCellToJson(cell));
                    farms[key] = {{"townId", farm.townId},
                        {"width", farm.width}, {"height", farm.height},
                        {"cells", cells}};
                }
                return farms;
            }()},
            {"lastTournamentDay", state.lastTournamentDay},
            {"ownedProperties", [&state] {
                json owned = json::object();
                for (const auto& [key, ownedState] : state.ownedProperties) {
                    json facilities = json::array();
                    for (const auto& facility : ownedState.facilities) {
                        facilities.push_back({{"facilityId", facility.facilityId},
                            {"readyDay", facility.readyDay}, {"grade", facility.grade},
                            {"upgradeReadyDay", facility.upgradeReadyDay},
                            {"pendingGrade", facility.pendingGrade}});
                    }
                    json animals = json::array();
                    for (const auto& animal : ownedState.animals) {
                        animals.push_back({{"speciesId", animal.speciesId},
                            {"acquiredDay", animal.acquiredDay},
                            {"growthDays", animal.growthDays},
                            {"fedThroughDay", animal.fedThroughDay},
                            {"nextProduceDay", animal.nextProduceDay},
                            {"nextBreedDay", animal.nextBreedDay}});
                    }
                    owned[key] = {{"propertyId", ownedState.propertyId},
                        {"facilities", facilities},
                        {"purchaseDay", ownedState.purchaseDay},
                        {"rented", ownedState.rented},
                        {"rentExpiryDay", ownedState.rentExpiryDay},
                        {"rentPaid", ownedState.rentPaid},
                        {"arrayTier", ownedState.arrayTier},
                        {"arrayChargeUnits", ownedState.arrayChargeUnits},
                        {"arrayEnabled", ownedState.arrayEnabled},
                        {"arrayLastUpkeepDay", ownedState.arrayLastUpkeepDay},
                        {"farmCropId", ownedState.farmCropId},
                        {"farmPlantedDay", ownedState.farmPlantedDay},
                        {"farmReadyDay", ownedState.farmReadyDay},
                        {"pondNextYieldDay", ownedState.pondNextYieldDay},
                        {"maids", ownedState.maids},
                        {"stewards", ownedState.stewards},
                        {"restockBudget", ownedState.restockBudget},
                        {"lastRestockDay", ownedState.lastRestockDay},
                        {"lastRestockReceipt", ownedState.lastRestockReceipt},
                        {"lastFacilityIncome", ownedState.lastFacilityIncome},
                        {"lastFacilityIncomeDay", ownedState.lastFacilityIncomeDay},
                        {"facilityIncomeLifetime", ownedState.facilityIncomeLifetime},
                        {"animals", animals}};
                }
                return owned;
            }()},
            {"propertyStorage", [&state] {
                json storage = json::object();
                for (const auto& [key, stacks] : state.propertyStorage) {
                    json entries = json::array();
                    for (const auto& stack : stacks)
                        entries.push_back({{"itemId", stack.itemId},
                            {"quantity", stack.quantity}, {"durability", stack.durability},
                            {"runes", stack.runes}, {"instanceId", stack.instanceId},
                            {"customTechniqueId", stack.customTechniqueId},
                            {"storedDay", stack.storedDay}});
                    storage[key] = entries;
                }
                return storage;
            }()},
            {"quests", [&state] {
                json quests = json::object();
                for (const auto& [questId, questState] : state.quests) {
                    json progress = json::object();
                    for (const auto& [index, amount] : questState.progress)
                        progress[std::to_string(index)] = amount;
                    quests[questId] = {{"stage", questState.stage},
                        {"acceptedDay", questState.acceptedDay}, {"progress", progress}};
                }
                return quests;
            }()},
            {"character", toJson(state.character)},
            {"world", {{"day", state.world.day}, {"npcs", npcs}}},
            {"crafting", toJson(state.crafting)}
        };
        const std::filesystem::path target(path);
        if (target.has_parent_path()) std::filesystem::create_directories(target.parent_path());
        std::ofstream output(target);
        if (!output) throw std::runtime_error("Unable to open save file for writing: " + path);
        output << root.dump(2);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool SaveManager::load(core::GameState& state, const std::string& path, std::string& error) {
    try {
        std::ifstream input(path);
        if (!input) throw std::runtime_error("Unable to open save file: " + path);
        json root;
        input >> root;
        const int version = root.value("schemaVersion", 0);
        if (version < 1 || version > SchemaVersion)
            throw std::runtime_error("Unsupported save schemaVersion");
        if (version < SchemaVersion)
            migrate(root, version, SchemaVersion);
        core::GameState loaded;
        loaded.rngState = root.value("rngState", 0x9E3779B97F4A7C15ull);
        loaded.roadSegmentFromTown = root.value("roadSegmentFromTown", std::string{});
        loaded.roadSegmentToTown = root.value("roadSegmentToTown", std::string{});
        loaded.roadSegmentTraveledMinutes =
            root.value("roadSegmentTraveledMinutes", 0);
        if (root.contains("transit")) {
            const auto& transit = root.at("transit");
            loaded.transit.active = transit.value("active", false);
            loaded.transit.fromId = transit.value("fromId", std::string{});
            loaded.transit.toId = transit.value("toId", std::string{});
            loaded.transit.fromKind = transit.value("fromKind", std::string{});
            loaded.transit.toKind = transit.value("toKind", std::string{});
            loaded.transit.townId = transit.value("townId", std::string{});
            loaded.transit.finalTownId = transit.value("finalTownId", std::string{});
            loaded.transit.routeFromTownId =
                transit.value("routeFromTownId", std::string{});
            loaded.transit.routeStartMinutes = transit.value("routeStartMinutes", 0);
            loaded.transit.cumulativeMinutes = transit.value("cumulativeMinutes", 0);
            loaded.transit.totalMinutes = transit.value("totalMinutes", 0);
            loaded.transit.traveledMinutes = transit.value("traveledMinutes", 0);
            loaded.transit.encounterCarryHours =
                transit.value("encounterCarryHours", 0.0);
            loaded.transit.travelSkillId =
                transit.value("travelSkillId", std::string{});
        }
        if (root.contains("visitedLocationIds"))
            loaded.visitedLocationIds = root.at("visitedLocationIds")
                .get<std::vector<std::string>>();
        loaded.deathPending = root.value("deathPending", false);
        loaded.deathCause = root.value("deathCause", std::string{});
        loaded.pendingHeirId = root.value("pendingHeirId", std::string{});
        if (root.contains("placedTraps")) {
            for (const auto& trapJson : root.at("placedTraps")) {
                core::PlacedTrapState trap;
                trap.locationId = trapJson.value("locationId", std::string{});
                trap.placedDay = trapJson.value("placedDay", 0LL);
                trap.tier = trapJson.value("tier", 0);
                if (!trap.locationId.empty())
                    loaded.placedTraps.push_back(std::move(trap));
            }
        }
        loaded.worldTemplateId = root.value("worldTemplateId", std::string{"frontier"});
        loaded.hasCharacter = root.value("hasCharacter", false);
        loaded.masterMode = root.value("masterMode", false);
        loaded.autoResolveFights = root.value("autoResolveFights", false);
        loaded.showIntentHints = root.value("showIntentHints", true);
        if (root.contains("chronicle")) {
            for (const auto& entryJson : root.at("chronicle")) {
                core::ChronicleEntry entry;
                entry.day = entryJson.value("day", 0LL);
                entry.hour = entryJson.value("hour", 0);
                entry.townId = entryJson.value("townId", std::string{});
                entry.category = entryJson.value("category", std::string{});
                entry.text = entryJson.value("text", std::string{});
                entry.importance = entryJson.value("importance", 0);
                loaded.chronicle.push_back(std::move(entry));
            }
        }
        loaded.hardcoreMode = root.value("hardcoreMode", false);
        if (root.contains("techniqueDeck"))
            loaded.techniqueDeck = root.at("techniqueDeck").get<std::vector<std::string>>();
        if (root.contains("observedTechniques"))
            loaded.observedTechniques = root.at("observedTechniques")
                .get<std::vector<std::string>>();
        if (root.contains("witnessPursuit")) {
            const auto& pursuit = root.at("witnessPursuit");
            loaded.witnessPursuit.active = pursuit.value("active", false);
            loaded.witnessPursuit.townId = pursuit.value("townId", std::string{});
            loaded.witnessPursuit.day = pursuit.value("day", 0LL);
            if (pursuit.contains("fleeingNpcIds"))
                loaded.witnessPursuit.fleeingNpcIds =
                    pursuit.at("fleeingNpcIds").get<std::vector<std::string>>();
        }
        if (root.contains("shop")) {
            const auto& shopJson = root.at("shop");
            loaded.shop.open = shopJson.value("open", false);
            loaded.shop.townId = shopJson.value("townId", std::string{});
            loaded.shop.buildingId = shopJson.value("buildingId", std::string{});
            if (shopJson.contains("stock"))
                loaded.shop.stock = shopJson.at("stock")
                    .get<std::unordered_map<std::string, int>>();
            if (shopJson.contains("prices"))
                loaded.shop.prices = shopJson.at("prices")
                    .get<std::unordered_map<std::string, int>>();
            loaded.shop.goldEarned = shopJson.value("goldEarned", 0);
            loaded.shop.supplyPropertyId =
                shopJson.value("supplyPropertyId", std::string{});
            loaded.shop.autoSupplyEnabled =
                shopJson.value("autoSupplyEnabled", false);
            loaded.shop.autoSupplyTarget =
                std::clamp(shopJson.value("autoSupplyTarget", 5), 1, 50);
            loaded.shop.lastAutoSupplyDay =
                shopJson.value("lastAutoSupplyDay", -1LL);
            loaded.shop.autoSuppliedLast =
                std::max(0, shopJson.value("autoSuppliedLast", 0));
        }
        if (root.contains("letters")) {
            for (const auto& letterJson : root.at("letters")) {
                core::LetterState letter;
                letter.id = letterJson.value("id", std::string{});
                letter.npcId = letterJson.value("npcId", std::string{});
                letter.npcName = letterJson.value("npcName", std::string{});
                letter.topic = letterJson.value("topic", std::string{});
                letter.reply = letterJson.value("reply", std::string{});
                letter.sentDay = letterJson.value("sentDay", 0LL);
                letter.deliverDay = letterJson.value("deliverDay", 0LL);
                letter.delivered = letterJson.value("delivered", false);
                letter.read = letterJson.value("read", false);
                letter.attachmentItemId =
                    letterJson.value("attachmentItemId", std::string{});
                letter.attachmentQuantity =
                    std::max(0, letterJson.value("attachmentQuantity", 0));
                letter.attachmentClaimed =
                    letterJson.value("attachmentClaimed", false);
                loaded.letters.push_back(std::move(letter));
            }
        }
        if (root.contains("encounteredTechniques"))
            loaded.encounteredTechniques = root.at("encounteredTechniques")
                .get<std::unordered_map<std::string, std::string>>();
        loaded.jailedUntilDay = root.value("jailedUntilDay", 0LL);
        loaded.jailTownId = root.value("jailTownId", std::string{});
        if (root.contains("townSpace") && root.at("townSpace").is_object()) {
            for (const auto& [townId, spaceJson] : root.at("townSpace").items()) {
                core::TownSpaceState space;
                if (spaceJson.contains("doors")) {
                    for (const auto& [key, doorJson] : spaceJson.at("doors").items()) {
                        core::TownDoorState door;
                        door.open = doorJson.value("open", false);
                        door.broken = doorJson.value("broken", false);
                        door.barred = doorJson.value("barred", false);
                        door.alarmTriggered = doorJson.value("alarmTriggered", false);
                        space.doors[key] = door;
                    }
                }
                if (spaceJson.contains("containers")) {
                    for (const auto& [key, containerJson] :
                         spaceJson.at("containers").items()) {
                        core::TownContainerState container;
                        container.looted = containerJson.value("looted", false);
                        container.opened = containerJson.value("opened", false);
                        container.lockLevel = containerJson.value("lockLevel", 0);
                        space.containers[key] = container;
                    }
                }
                if (spaceJson.contains("discoveredRoomIds"))
                    space.discoveredRoomIds = spaceJson.at("discoveredRoomIds")
                        .get<std::vector<std::string>>();
                space.alarmLevel = std::max(0, spaceJson.value("alarmLevel", 0));
                space.alarmUntilDay = spaceJson.value("alarmUntilDay", 0LL);
                space.trespass = spaceJson.value("trespass", false);
                space.trespassBuildingId =
                    spaceJson.value("trespassBuildingId", std::string{});
                space.playerGridX = std::max(0, spaceJson.value("playerGridX", 1));
                space.playerGridY = std::max(0, spaceJson.value("playerGridY", 1));
                space.currentBuildingId =
                    spaceJson.value("currentBuildingId", std::string{});
                space.currentRoomId = spaceJson.value("currentRoomId", std::string{});
                space.awareness = spaceJson.value("awareness", std::string{"unaware"});
                space.suspicion = std::max(0, spaceJson.value("suspicion", 0));
                space.hidden = spaceJson.value("hidden", false);
                loaded.townSpace[townId] = std::move(space);
            }
        }
        if (root.contains("pendingLoot")) {
            const auto& pile = root.at("pendingLoot");
            loaded.pendingLoot.active = pile.value("active", false);
            loaded.pendingLoot.sourceName = pile.value("sourceName", std::string{});
            loaded.pendingLoot.sourceKind = pile.value("sourceKind", std::string{});
            loaded.pendingLoot.townId = pile.value("townId", std::string{});
            loaded.pendingLoot.expiresDay = pile.value("expiresDay", 0LL);
            loaded.pendingLoot.stolen = pile.value("stolen", false);
            if (pile.contains("entries")) {
                for (const auto& entryJson : pile.at("entries")) {
                    core::LootEntry entry;
                    entry.entryId = entryJson.value("entryId", std::string{});
                    entry.itemId = entryJson.value("itemId", std::string{});
                    entry.quantity = entryJson.value("quantity", 0);
                    entry.instanceId = entryJson.value("instanceId", std::string{});
                    entry.durability = entryJson.value("durability", 0);
                    entry.currency = core::currencyFromId(
                        entryJson.value("currency", std::string{"gold"}));
                    entry.isCurrency = entryJson.value("isCurrency", false);
                    entry.stolen = entryJson.value("stolen", false);
                    loaded.pendingLoot.entries.push_back(std::move(entry));
                }
            }
        }
        if (root.contains("checkpoint")) {
            const auto& checkpoint = root.at("checkpoint");
            loaded.checkpoint.has = checkpoint.value("has", false);
            if (loaded.checkpoint.has && checkpoint.contains("character"))
                loaded.checkpoint.character = characterFromJson(checkpoint.at("character"));
            if (loaded.checkpoint.has && checkpoint.contains("crafting"))
                loaded.checkpoint.crafting = craftingFromJson(checkpoint.at("crafting"));
        }
        if (root.contains("discoveredSites")) {
            for (const auto& siteJson : root.at("discoveredSites")) {
                core::DiscoveredSiteState site;
                site.instanceId = siteJson.value("instanceId", std::string{});
                site.templateId = siteJson.value("templateId", std::string{});
                site.parentId = siteJson.value("parentId", std::string{});
                site.townId = siteJson.value("townId", std::string{});
                site.ancient = siteJson.value("ancient", false);
                site.clearedDay = siteJson.value("clearedDay", -1LL);
                if (siteJson.contains("rooms")) {
                    for (const auto& roomJson : siteJson.at("rooms")) {
                        core::SiteRoomState room;
                        room.kind = roomJson.value("kind", std::string{});
                        room.enemyProfileId = roomJson.value("enemyProfileId", std::string{});
                        room.lootTableId = roomJson.value("lootTableId", std::string{});
                        room.inscription = roomJson.value("inscription", std::string{});
                        room.cleared = roomJson.value("cleared", false);
                        room.lockLevel = roomJson.value("lockLevel", 0);
                        site.rooms.push_back(std::move(room));
                    }
                }
                loaded.discoveredSites.push_back(std::move(site));
            }
        }
        loaded.activeSiteId = root.value("activeSiteId", std::string{});
        loaded.activeRoomIndex = root.value("activeRoomIndex", 0);
        loaded.verboseCombatLog = root.value("verboseCombatLog", false);
        loaded.hoursIntoDay = root.value("hoursIntoDay", 0.0);
        if (root.contains("activity")) loaded.activity = activityFromJson(root.at("activity"));
        if (root.contains("playerJob") && root.at("playerJob").is_object()) {
            const auto& job = root.at("playerJob");
            loaded.playerJob.active = job.value("active", false);
            loaded.playerJob.jobId = job.value("jobId", std::string{});
            loaded.playerJob.townId = job.value("townId", std::string{});
            loaded.playerJob.buildingId = job.value("buildingId", std::string{});
            loaded.playerJob.employerNpcId = job.value("employerNpcId", std::string{});
            loaded.playerJob.jobType = job.value("jobType", std::string{"contract"});
            loaded.playerJob.shiftStartHour = job.value("shiftStartHour", 8);
            loaded.playerJob.shiftEndHour = job.value("shiftEndHour", 16);
            loaded.playerJob.salaryPerShift = job.value("salaryPerShift", 0);
            loaded.playerJob.hiredDay = job.value("hiredDay", 0LL);
            loaded.playerJob.lastShiftDay = job.value("lastShiftDay", -1LL);
            loaded.playerJob.missedShifts = job.value("missedShifts", 0);
            loaded.playerJob.standing = job.value("standing", 50);
        }
        if (root.contains("dailyJobLastWorked") &&
            root.at("dailyJobLastWorked").is_object()) {
            for (const auto& [key, day] : root.at("dailyJobLastWorked").items())
                loaded.dailyJobLastWorked[key] = day.get<long long>();
        }
        loaded.currentTownId = root.value("currentTownId", std::string{"green_river_town"});
        loaded.townLastRestockDay = root.value("townLastRestockDay", 0);
        if (root.contains("townTreasury"))
            loaded.townTreasury = root.at("townTreasury")
                .get<std::unordered_map<std::string, long long>>();
        if (root.contains("townStock")) {
            for (const auto& [townId, stockJson] : root.at("townStock").items())
                loaded.townStock[townId] =
                    stockJson.get<std::unordered_map<std::string, int>>();
        }
        if (root.contains("townAssortments") && root.at("townAssortments").is_object()) {
            for (const auto& [townId, townJson] : root.at("townAssortments").items()) {
                if (!townJson.is_object()) continue;
                for (const auto& [buildingId, snapshotJson] : townJson.items()) {
                    if (!snapshotJson.is_object()) continue;
                    core::GameState::TownAssortmentState snapshot;
                    snapshot.restockEpoch = snapshotJson.value("restockEpoch", -1LL);
                    snapshot.generatedDay = snapshotJson.value("generatedDay", -1LL);
                    if (snapshotJson.contains("itemIds") && snapshotJson.at("itemIds").is_array()) {
                        for (const auto& id : snapshotJson.at("itemIds"))
                            snapshot.itemIds.push_back(id.get<std::string>());
                    }
                    loaded.townAssortments[townId][buildingId] = std::move(snapshot);
                }
            }
        }
        if (root.contains("townExchange")) {
            for (const auto& [townId, exchangeJson] : root.at("townExchange").items()) {
                core::ExchangeState exchange;
                exchange.spiritStonesAvailable = exchangeJson.value("spiritStonesAvailable", 0);
                exchange.goldReserve = exchangeJson.value("goldReserve", 0);
                exchange.lastRestockDay = exchangeJson.value("lastRestockDay", 0);
                loaded.townExchange[townId] = exchange;
            }
        }
        if (root.contains("townMarkets") && root.at("townMarkets").is_object())
            for (const auto& [townId, marketJson] : root.at("townMarkets").items())
                loaded.townMarkets[townId] = marketFromJson(marketJson);
        if (root.contains("caravans") && root.at("caravans").is_array())
            for (const auto& caravanJson : root.at("caravans"))
                loaded.caravans.push_back(caravanFromJson(caravanJson));
        if (root.contains("buyOrders") && root.at("buyOrders").is_object()) {
            for (const auto& [townId, ordersJson] : root.at("buyOrders").items()) {
                if (!ordersJson.is_array()) continue;
                for (const auto& orderJson : ordersJson)
                    loaded.buyOrders[townId].push_back(buyOrderFromJson(orderJson));
            }
        }
        if (root.contains("auctionListings") && root.at("auctionListings").is_array())
            for (const auto& listingJson : root.at("auctionListings"))
                loaded.auctionListings.push_back(auctionFromJson(listingJson));
        loaded.nextMarketId = root.value("nextMarketId", 1LL);
        if (root.contains("questBoards") && root.at("questBoards").is_object()) {
            for (const auto& [townId, boardJson] : root.at("questBoards").items()) {
                core::QuestBoardState board;
                board.generatedDay = boardJson.value("generatedDay", -1LL);
                if (boardJson.contains("offers") && boardJson.at("offers").is_array())
                    for (const auto& offerJson : boardJson.at("offers"))
                        board.offers.push_back(questOfferFromJson(offerJson));
                loaded.questBoards[townId] = std::move(board);
            }
        }
        if (root.contains("dynamicQuests") && root.at("dynamicQuests").is_object())
            for (const auto& [id, questJson] : root.at("dynamicQuests").items())
                loaded.dynamicQuests[id] = dynamicQuestFromJson(questJson);
        loaded.nextQuestInstanceId = root.value("nextQuestInstanceId", 1LL);
        if (root.contains("npcLoadoutStates") && root.at("npcLoadoutStates").is_object())
            for (const auto& [id, snapshotJson] : root.at("npcLoadoutStates").items())
                loaded.npcLoadoutStates[id] = npcLoadoutFromJson(snapshotJson);
        if (root.contains("npcObservations") && root.at("npcObservations").is_object())
            for (const auto& [id, observationJson] : root.at("npcObservations").items())
                loaded.npcObservations[id] = npcObservationFromJson(observationJson);
        if (root.contains("gatherPressure") && root.at("gatherPressure").is_object())
            for (const auto& [key, value] : root.at("gatherPressure").items())
                if (value.is_number()) loaded.gatherPressure[key] = value.get<double>();
        if (root.contains("gatherPressureDay") && root.at("gatherPressureDay").is_object())
            for (const auto& [key, value] : root.at("gatherPressureDay").items())
                if (value.is_number_integer()) loaded.gatherPressureDay[key] = value.get<long long>();
        if (root.contains("grantedPromotionKits") && root.at("grantedPromotionKits").is_array())
            for (const auto& entry : root.at("grantedPromotionKits"))
                if (entry.is_string()) loaded.grantedPromotionKits.insert(entry.get<std::string>());
        if (root.contains("grantedPromotionKits") && root.at("grantedPromotionKits").is_array())
            for (const auto& entry : root.at("grantedPromotionKits"))
                if (entry.is_string()) loaded.grantedPromotionKits.insert(entry.get<std::string>());
        if (root.contains("uiFilters") && root.at("uiFilters").is_object())
            for (const auto& [id, filterJson] : root.at("uiFilters").items())
                loaded.uiFilters[id] = uiFilterFromJson(filterJson);
        if (root.contains("townPulse")) {
            for (const auto& [townId, pulseJson] : root.at("townPulse").items()) {
                core::TownPulseState pulse;
                if (pulseJson.contains("postedJobIds"))
                    pulse.postedJobIds =
                        pulseJson.at("postedJobIds").get<std::vector<std::string>>();
                if (pulseJson.contains("jobPayMultipliers"))
                    pulse.jobPayMultipliers = pulseJson.at("jobPayMultipliers")
                        .get<std::unordered_map<std::string, double>>();
                pulse.jobsPostedDay = pulseJson.value("jobsPostedDay", 0LL);
                pulse.activeEventKind = pulseJson.value("activeEventKind", std::string{});
                pulse.activeEventMessage =
                    pulseJson.value("activeEventMessage", std::string{});
                pulse.eventExpiresDay = pulseJson.value("eventExpiresDay", 0LL);
                pulse.eventSeverity = std::clamp(pulseJson.value("eventSeverity", 0), 0, 3);
                pulse.completedGuardShifts =
                    std::max(0, pulseJson.value("completedGuardShifts", 0));
                pulse.weatherKind = pulseJson.value("weatherKind", std::string{"clear"});
                pulse.banditSuppressedUntilDay =
                    pulseJson.value("banditSuppressedUntilDay", 0LL);
                pulse.pendingBanditBounties =
                    std::max(0, pulseJson.value("pendingBanditBounties", 0));
                pulse.pendingBeastBounties =
                    std::max(0, pulseJson.value("pendingBeastBounties", 0));
                pulse.deerSuppressedUntilDay =
                    pulseJson.value("deerSuppressedUntilDay", 0LL);
                pulse.playerBounty = std::max(0, pulseJson.value("playerBounty", 0));
                pulse.bountyUntilDay = pulseJson.value("bountyUntilDay", 0LL);
                if (pulseJson.contains("rumorBoard") && pulseJson.at("rumorBoard").is_array()) {
                    for (const auto& cardJson : pulseJson.at("rumorBoard")) {
                        core::TownPulseState::RumorCard card;
                        card.id = cardJson.value("id", std::string{});
                        card.text = cardJson.value("text", std::string{});
                        card.kind = cardJson.value("kind", std::string{});
                        card.targetId = cardJson.value("targetId", std::string{});
                        pulse.rumorBoard.push_back(std::move(card));
                    }
                }
                pulse.rumorBoardDay = pulseJson.value("rumorBoardDay", -1LL);
                pulse.rumorListens = std::max(0, pulseJson.value("rumorListens", 0));
                pulse.rumorRoundsBought =
                    std::max(0, pulseJson.value("rumorRoundsBought", 0));
                if (pulseJson.contains("preySuppressedUntilDay") &&
                    pulseJson.at("preySuppressedUntilDay").is_object()) {
                    for (const auto& [speciesId, until] :
                         pulseJson.at("preySuppressedUntilDay").items())
                        pulse.preySuppressedUntilDay[speciesId] = until.get<long long>();
                }
                loaded.townPulse[townId] = pulse;
            }
        }
        if (root.contains("organizationTaskPostings")) {
            for (const auto& [orgId, tasksJson] :
                 root.at("organizationTaskPostings").items())
                loaded.organizationTaskPostings[orgId] =
                    tasksJson.get<std::vector<std::string>>();
        }
        loaded.organizationTasksPostedDay = root.value("organizationTasksPostedDay", 0LL);
        if (root.contains("npcFavor"))
            loaded.npcFavor = root.at("npcFavor").get<std::unordered_map<std::string, int>>();
        loaded.exhaustionStrikes = std::max(0, root.value("exhaustionStrikes", 0));
        if (root.contains("serviceKeeperOverrides"))
            loaded.serviceKeeperOverrides = root.at("serviceKeeperOverrides")
                .get<std::unordered_map<std::string, std::string>>();
        if (root.contains("organizationRelations"))
            loaded.organizationRelations = root.at("organizationRelations")
                .get<std::unordered_map<std::string,
                    std::unordered_map<std::string, int>>>();
        if (root.contains("organizationWorld")) {
            for (const auto& [orgId, worldJson] : root.at("organizationWorld").items()) {
                core::OrganizationWorldState world;
                if (worldJson.contains("project")) {
                    const auto& projectJson = worldJson.at("project");
                    world.project.projectId = projectJson.value("projectId", std::string{});
                    world.project.title = projectJson.value("title", std::string{});
                    world.project.kind = projectJson.value("kind", std::string{});
                    world.project.startedDay = projectJson.value("startedDay", 0LL);
                    world.project.expiresDay = projectJson.value("expiresDay", 0LL);
                    world.project.progress = projectJson.value("progress", 0.0);
                    world.project.target = projectJson.value("target", 20.0);
                    world.project.effectMagnitude =
                        projectJson.value("effectMagnitude", 1.0);
                    world.project.effectKind =
                        projectJson.value("effectKind", std::string{});
                    world.project.playerEligible =
                        projectJson.value("playerEligible", true);
                    world.project.outcome = projectJson.value("outcome", std::string{});
                }
                world.lastProjectDay = worldJson.value("lastProjectDay", -1000000LL);
                if (worldJson.contains("influenceByTown"))
                    world.influenceByTown = worldJson.at("influenceByTown")
                        .get<std::unordered_map<std::string, double>>();
                world.patronNpcId = worldJson.value("patronNpcId", std::string{});
                world.internalRivalNpcId =
                    worldJson.value("internalRivalNpcId", std::string{});
                world.publicStanding = worldJson.value("publicStanding", 50.0);
                if (worldJson.contains("roleHolders"))
                    world.roleHolders = worldJson.at("roleHolders")
                        .get<std::unordered_map<std::string, std::string>>();
                world.patronInfluence = worldJson.value("patronInfluence", 0.0);
                world.rivalInfluence = worldJson.value("rivalInfluence", 0.0);
                world.politicalStability =
                    worldJson.value("politicalStability", 50.0);
                if (world.politicalStability <= 0.0) world.politicalStability = 50.0;
                world.lastPowerShiftDay =
                    worldJson.value("lastPowerShiftDay", -1000000LL);
                world.lastPoliticalEvent =
                    worldJson.value("lastPoliticalEvent", std::string{});
                loaded.organizationWorld[orgId] = std::move(world);
            }
        }
        loaded.currentLocationId = root.value("currentLocationId", std::string{});
        loaded.worldGridX = root.value("worldGridX", loaded.worldGridX);
        loaded.worldGridY = root.value("worldGridY", loaded.worldGridY);
        loaded.worldRegionTownId = root.value("worldRegionTownId",
            loaded.currentTownId);
        loaded.inLocalArea = root.value("inLocalArea", false);
        loaded.localAreaTownId = root.value("localAreaTownId", std::string{});
        loaded.localAreaX = root.value("localAreaX", 0);
        loaded.localAreaY = root.value("localAreaY", 0);
        loaded.localAreaBiomeId = root.value("localAreaBiomeId", std::string{});
        loaded.localAreaLayer = root.value("localAreaLayer", std::string{"surface"});
        loaded.localPlayerX = root.value("localPlayerX", 0);
        loaded.localPlayerY = root.value("localPlayerY", 0);
        loaded.wildsPlayerX = root.value("wildsPlayerX", -1);
        loaded.wildsPlayerY = root.value("wildsPlayerY", -1);
        loaded.wildsPlayerLocationId =
            root.value("wildsPlayerLocationId", std::string{});
        const auto loadTombstones = [&root](const char* key) {
            std::unordered_map<std::string,
                               std::unordered_map<std::string, long long>> out;
            if (root.contains(key) && root.at(key).is_object())
                for (const auto& [outer, innerJson] : root.at(key).items())
                    if (innerJson.is_object())
                        out[outer] = innerJson.get<
                            std::unordered_map<std::string, long long>>();
            return out;
        };
        loaded.backgroundNpcDead = loadTombstones("backgroundNpcDead");
        loaded.wildBeastKills = loadTombstones("wildBeastKills");
        if (root.contains("wildernessDirectors") &&
            root.at("wildernessDirectors").is_object()) {
            for (const auto& [areaId, directorJson] : root.at("wildernessDirectors").items()) {
                if (!directorJson.is_object()) continue;
                core::WildernessDirectorState director;
                director.lastSimulatedDay = directorJson.value("lastSimulatedDay", -1LL);
                director.banditPressure = directorJson.value("banditPressure", 1.0);
                director.beastPressure = directorJson.value("beastPressure", 1.0);
                director.travellerTraffic = directorJson.value("travellerTraffic", 1.0);
                director.resourcePressure = directorJson.value("resourcePressure", 1.0);
                if (directorJson.contains("clearedLairIds"))
                    director.clearedLairIds = directorJson.at("clearedLairIds")
                        .get<std::vector<std::string>>();
                if (directorJson.contains("harvestedResourceNodes"))
                    director.harvestedResourceNodes = directorJson.at("harvestedResourceNodes")
                        .get<std::unordered_map<std::string, long long>>();
                loaded.wildernessDirectors[areaId] = std::move(director);
            }
        }
        if (root.contains("fires") && root.at("fires").is_array()) {
            for (const auto& fireJson : root.at("fires")) {
                if (!fireJson.is_object()) continue;
                core::FireState fire;
                fire.id = fireJson.value("id", std::string{});
                if (fire.id.empty()) continue;
                fire.areaKey = fireJson.value("areaKey", std::string{});
                fire.kind = fireJson.value("kind", std::string{"camp"});
                fire.x = fireJson.value("x", 0);
                fire.y = fireJson.value("y", 0);
                fire.lit = fireJson.value("lit", true);
                if (fireJson.contains("batches") && fireJson.at("batches").is_array()) {
                    for (const auto& batchJson : fireJson.at("batches")) {
                        if (!batchJson.is_object()) continue;
                        core::FireBatchState batch;
                        batch.id = batchJson.value("id", std::string{});
                        batch.itemId = batchJson.value("itemId", std::string{});
                        if (batch.itemId.empty()) continue;
                        batch.quantity = std::max(1, batchJson.value("quantity", 1));
                        batch.placedAtMinutes =
                            batchJson.value("placedAtMinutes", 0.0);
                        batch.durationMinutes = std::max(0.0,
                            batchJson.value("durationMinutes", 0.0));
                        batch.resolved = batchJson.value("resolved", false);
                        batch.resultItemId =
                            batchJson.value("resultItemId", std::string{});
                        batch.resultQuantity = std::max(0,
                            batchJson.value("resultQuantity", 0));
                        fire.batches.push_back(std::move(batch));
                    }
                }
                loaded.fires.push_back(std::move(fire));
            }
        }
        if (root.contains("discoveryLastDay"))
            loaded.discoveryLastDay = root.at("discoveryLastDay")
                .get<std::unordered_map<std::string, long long>>();
        if (root.contains("nodeHarvests"))
            loaded.nodeHarvests = root.at("nodeHarvests")
                .get<std::unordered_map<std::string, int>>();
        if (root.contains("hiveLevels"))
            loaded.hiveLevels = root.at("hiveLevels").get<std::unordered_map<std::string, int>>();
        if (root.contains("hiveLastTendDay"))
            loaded.hiveLastTendDay = root.at("hiveLastTendDay")
                .get<std::unordered_map<std::string, long long>>();
        if (root.contains("farms") && root.at("farms").is_object()) {
            for (const auto& [key, farmJson] : root.at("farms").items()) {
                core::FarmState farm;
                farm.townId = farmJson.value("townId", std::string{});
                farm.width = std::clamp(farmJson.value("width", 6), 1, 16);
                farm.height = std::clamp(farmJson.value("height", 4), 1, 16);
                farm.cells.assign(static_cast<std::size_t>(farm.width) *
                    static_cast<std::size_t>(farm.height), core::FarmCellState{});
                if (farmJson.contains("cells") && farmJson.at("cells").is_array()) {
                    const auto& cells = farmJson.at("cells");
                    for (std::size_t i = 0; i < farm.cells.size() && i < cells.size(); ++i)
                        farm.cells[i] = farmCellFromJson(cells[i]);
                }
                loaded.farms[key] = std::move(farm);
            }
        }
        loaded.lastTournamentDay = root.value("lastTournamentDay", -1000000LL);
        if (root.contains("quests")) {
            for (const auto& [questId, questJson] : root.at("quests").items()) {
                core::QuestState questState;
                questState.stage = std::clamp(questJson.value("stage", 1), 1, 2);
                questState.acceptedDay = questJson.value("acceptedDay", 0LL);
                if (questJson.contains("progress")) {
                    for (const auto& [indexKey, amount] : questJson.at("progress").items())
                        questState.progress[std::stoi(indexKey)] = amount.get<int>();
                }
                loaded.quests[questId] = questState;
            }
        }
        if (root.contains("ownedProperties")) {
            for (const auto& [key, ownedJson] : root.at("ownedProperties").items()) {
                core::OwnedPropertyState owned;
                owned.propertyId = ownedJson.value("propertyId", key);
                owned.purchaseDay = ownedJson.value("purchaseDay", 0LL);
                if (ownedJson.contains("facilities")) {
                    for (const auto& facilityJson : ownedJson.at("facilities")) {
                        core::OwnedFacilityState facility;
                        facility.facilityId = facilityJson.value("facilityId", std::string{});
                        facility.readyDay = facilityJson.value("readyDay", 0LL);
                        facility.grade = std::max(1, facilityJson.value("grade", 1));
                        facility.upgradeReadyDay = facilityJson.value("upgradeReadyDay", 0LL);
                        facility.pendingGrade = facilityJson.value("pendingGrade", 0);
                        if (!facility.facilityId.empty())
                            owned.facilities.push_back(std::move(facility));
                    }
                } else {
                    const std::string legacyId = ownedJson.value("facilityId", std::string{});
                    if (!legacyId.empty())
                        owned.facilities.push_back({legacyId,
                            ownedJson.value("facilityReadyDay", 0LL)});
                }
                owned.rented = ownedJson.value("rented", false);
                owned.rentExpiryDay = ownedJson.value("rentExpiryDay", 0LL);
                owned.rentPaid = ownedJson.value("rentPaid", 0);
                owned.arrayTier = ownedJson.value("arrayTier", 0);
                owned.arrayChargeUnits = ownedJson.value("arrayChargeUnits", 0.0);
                owned.arrayEnabled = ownedJson.value("arrayEnabled", true);
                owned.arrayLastUpkeepDay = ownedJson.value("arrayLastUpkeepDay", -1LL);
                owned.farmCropId = ownedJson.value("farmCropId", std::string{});
                owned.farmPlantedDay = ownedJson.value("farmPlantedDay", -1LL);
                owned.farmReadyDay = ownedJson.value("farmReadyDay", 0LL);
                owned.pondNextYieldDay = ownedJson.value("pondNextYieldDay", 0LL);
                owned.maids = ownedJson.value("maids", 0);
                owned.stewards = ownedJson.value("stewards", 0);
                owned.restockBudget = ownedJson.value("restockBudget", 0);
                owned.lastRestockDay = ownedJson.value("lastRestockDay", -1LL);
                owned.lastRestockReceipt = ownedJson.value("lastRestockReceipt", std::string{});
                owned.lastFacilityIncome = ownedJson.value("lastFacilityIncome", 0);
                owned.lastFacilityIncomeDay =
                    ownedJson.value("lastFacilityIncomeDay", -1LL);
                owned.facilityIncomeLifetime =
                    std::max(0, ownedJson.value("facilityIncomeLifetime", 0));
                if (ownedJson.contains("animals")) {
                    for (const auto& animalJson : ownedJson.at("animals")) {
                        core::PenAnimalState animal;
                        animal.speciesId = animalJson.value("speciesId", std::string{});
                        animal.acquiredDay = animalJson.value("acquiredDay", 0LL);
                        animal.growthDays = animalJson.value("growthDays", 0);
                        animal.fedThroughDay = animalJson.value("fedThroughDay", -1LL);
                        animal.nextProduceDay = animalJson.value("nextProduceDay", 0LL);
                        animal.nextBreedDay = animalJson.value("nextBreedDay", 0LL);
                        if (!animal.speciesId.empty())
                            owned.animals.push_back(std::move(animal));
                    }
                }
                loaded.ownedProperties[key] = owned;
            }
        }
        if (root.contains("propertyStorage")) {
            for (const auto& [key, stacksJson] : root.at("propertyStorage").items()) {
                for (const auto& stackJson : stacksJson) {
                    core::InventoryStack stack;
                    stack.itemId = stackJson.value("itemId", std::string{});
                    stack.quantity = stackJson.value("quantity", 0);
                    stack.durability = stackJson.value("durability", 100);
                    if (stackJson.contains("runes"))
                        stack.runes = stackJson.at("runes").get<std::vector<std::string>>();
                    stack.instanceId = stackJson.value("instanceId", std::string{});
                    stack.customTechniqueId =
                        stackJson.value("customTechniqueId", std::string{});
                    stack.storedDay = stackJson.value("storedDay", -1LL);
                    if (stackJson.contains("customTechnique"))
                        stack.customTechnique =
                            customTechniqueFromJson(stackJson.at("customTechnique"));
                    if (!stack.itemId.empty() && stack.quantity > 0)
                        loaded.propertyStorage[key].push_back(std::move(stack));
                }
            }
        }
        if (root.contains("character")) loaded.character = characterFromJson(root.at("character"));
        if (root.contains("crafting")) loaded.crafting = craftingFromJson(root.at("crafting"));
        if (root.contains("world")) {
            const auto& world = root.at("world");
            loaded.world.day = world.value("day", 0);
            if (world.contains("npcs")) {
                for (const auto& npcJson : world.at("npcs")) loaded.world.npcs.push_back(npcFromJson(npcJson));
            }
        }
        if (loaded.hasCharacter) core::syncGoldCoinsToInventory(loaded.character);
        if (loaded.checkpoint.has) core::syncGoldCoinsToInventory(loaded.checkpoint.character);
        if (!loaded.hasCharacter && loaded.character.raceId.empty())
            throw std::runtime_error("Save file contains no character");
        state = std::move(loaded);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool SaveManager::exists(const std::string& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

} // namespace terra::systems
