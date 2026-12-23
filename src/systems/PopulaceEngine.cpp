#include "systems/PopulaceEngine.h"

#include <algorithm>
#include <set>

namespace terra::systems {
namespace {

const registry::TownBuildingDefinition* findBuildingByService(
    const registry::TownDefinition& town, const std::string& service) {
    for (const auto& building : town.buildings)
        if (building.serviceType == service) return &building;
    return nullptr;
}

bool buildingExists(const registry::TownDefinition& town, const std::string& id) {
    if (id.empty()) return false;
    for (const auto& building : town.buildings)
        if (building.id == id) return true;
    return false;
}

std::vector<std::string> organizationsInTown(
    const registry::TownDefinition& town, const registry::GameDataRegistry* data) {
    std::set<std::string> present;
    if (data != nullptr) {
        for (const auto& org : data->organizations())
            if (org.headquartersTownId == town.id) present.insert(org.id);
    }
    for (const auto& building : town.buildings)
        if (!building.organizationId.empty()) present.insert(building.organizationId);
    return {present.begin(), present.end()};
}

} // namespace

bool PopulaceEngine::isWorking(const BackgroundNpc& npc, int hour) {
    if (npc.workStartHour <= npc.workEndHour)
        return hour >= npc.workStartHour && hour < npc.workEndHour;
    return hour >= npc.workStartHour || hour < npc.workEndHour;
}

std::string PopulaceEngine::locationAt(const BackgroundNpc& npc, int hour,
                                       const registry::TownDefinition& town) {
    if (isWorking(npc, hour)) return npc.workplaceId;
    if (hour >= 18 && hour < 22) {
        if (npc.leisureHint == "tavern") {
            if (const auto* tavern = findBuildingByService(town, "tavern"))
                return tavern->id;
        } else if (npc.leisureHint == "market") {
            if (const auto* market = findBuildingByService(town, "market"))
                return market->id;
            if (const auto* store = findBuildingByService(town, "general_store"))
                return store->id;
        }
        return "";
    }
    return npc.homeId;
}

std::string PopulaceEngine::anchorKindAt(const BackgroundNpc& npc, int hour) {
    if (isWorking(npc, hour)) return npc.workplaceKind;
    if (hour >= 18 && hour < 22) return "building";
    return npc.homeId.empty() ? "plaza" : "building";
}

std::string PopulaceEngine::preferredAnchorId(
    const BackgroundNpc& npc, int hour, const registry::TownDefinition& town,
    const std::vector<NpcAnchor>& anchors) {
    const auto hasAnchor = [&anchors](const std::string& id) {
        for (const auto& anchor : anchors)
            if (anchor.id == id) return true;
        return false;
    };
    const std::string location = locationAt(npc, hour, town);
    if (!location.empty() && buildingExists(town, location) &&
        hasAnchor("door:" + location))
        return "door:" + location;
    if (anchorKindAt(npc, hour) == "gate") {
        for (const auto& anchor : anchors)
            if (anchor.kind == "gate") return anchor.id;
    }
    if (!npc.homeId.empty() && buildingExists(town, npc.homeId) &&
        hasAnchor("door:" + npc.homeId))
        return "door:" + npc.homeId;
    for (const auto& anchor : anchors)
        if (anchor.kind == "plaza") return anchor.id;
    return {};
}

std::vector<BackgroundNpc> PopulaceEngine::generateForTown(
    const registry::TownDefinition& town, const registry::PopulaceDefinition& populace) {
    return generateForTown(town, populace, nullptr);
}

std::vector<BackgroundNpc> PopulaceEngine::generateForTown(
    const registry::TownDefinition& town, const registry::PopulaceDefinition& populace,
    const registry::GameDataRegistry* data) {
    std::vector<BackgroundNpc> roster;
    if (populace.roles.empty() || populace.givenNames.empty() ||
        populace.surnames.empty())
        return roster;

    core::SeededRng rng(stableSeed(town.id + "|populace"));

    // Role counts: tier defaults merged with per-town overrides.
    std::unordered_map<std::string, int> counts;
    if (const auto found = populace.tierDefaults.find(town.tierId);
        found != populace.tierDefaults.end())
        counts = found->second;
    const registry::PopulaceTownOverride* townOverride = nullptr;
    if (const auto found = populace.townOverrides.find(town.id);
        found != populace.townOverrides.end()) {
        townOverride = &found->second;
        for (const auto& [roleId, count] : townOverride->counts) counts[roleId] = count;
    }

    // Residences shuffled once (seeded); homes round-robin over the shuffle.
    std::vector<std::string> residences;
    for (const auto& building : town.buildings)
        if (building.serviceType == "residence") residences.push_back(building.id);
    {
        std::vector<int> order(residences.size());
        for (int i = 0; i < static_cast<int>(order.size()); ++i) order[static_cast<std::size_t>(i)] = i;
        shuffleIndices(order, rng);
        std::vector<std::string> shuffled;
        for (const int idx : order) shuffled.push_back(residences[static_cast<std::size_t>(idx)]);
        residences = std::move(shuffled);
    }

    const std::vector<std::string> townOrganizations =
        organizationsInTown(town, data);

    std::set<std::string> usedNames;
    for (const auto& npcDef : town.npcs) usedNames.insert(npcDef.name);

    int index = 0;
    for (const auto& role : populace.roles) {
        const auto countIt = counts.find(role.id);
        const int count = countIt != counts.end() ? std::max(0, countIt->second) : 0;
        for (int n = 0; n < count; ++n, ++index) {
            BackgroundNpc npc;
            npc.id = "bg:" + town.id + ":" + std::to_string(index);
            npc.townId = town.id;
            npc.roleId = role.id;
            npc.occupation = role.occupation;
            npc.workStartHour = role.workStartHour;
            npc.workEndHour = role.workEndHour;
            npc.leisureHint = role.leisureHint;
            npc.wealthMin = role.wealthMin;
            npc.wealthMax = role.wealthMax;
            npc.lootTableId = role.lootTableId;
            npc.realmTier = role.realmTier;
            npc.combatStyleLevels = role.combatStyleLevels;
            npc.combatAiTier = role.combatAiTier;
            npc.itemBudgetId = role.itemBudgetId;
            npc.dialogueLines = role.dialogueLines;
            npc.paletteSeed = rng.rangeInt(0, 1000000);

            // Unique display name.
            std::string name;
            for (int attempt = 0; attempt < 60; ++attempt) {
                std::string candidate =
                    populace.givenNames[static_cast<std::size_t>(
                        rng.rangeInt(0, static_cast<int>(populace.givenNames.size()) - 1))] +
                    " " +
                    populace.surnames[static_cast<std::size_t>(
                        rng.rangeInt(0, static_cast<int>(populace.surnames.size()) - 1))];
                if (usedNames.count(candidate)) continue;
                name = std::move(candidate);
                break;
            }
            if (name.empty()) {
                name = populace.givenNames[static_cast<std::size_t>(
                           rng.rangeInt(0, static_cast<int>(populace.givenNames.size()) - 1))] +
                    " " +
                    populace.surnames[static_cast<std::size_t>(
                        rng.rangeInt(0, static_cast<int>(populace.surnames.size()) - 1))] +
                    " " + std::to_string(index);
            }
            usedNames.insert(name);
            if ((role.id == "elder" || role.id == "child") &&
                !populace.epithets.empty() && rng.chance(0.4)) {
                name += " " + populace.epithets[static_cast<std::size_t>(
                                  rng.rangeInt(0, static_cast<int>(populace.epithets.size()) - 1))];
            }
            npc.name = name;
            npc.flavorLine = role.dialogueLines.empty()
                ? ""
                : role.dialogueLines[static_cast<std::size_t>(rng.rangeInt(
                      0, static_cast<int>(role.dialogueLines.size()) - 1))];

            // Workplace from service preferences (first matching service with
            // an available building; seeded pick within that service).
            npc.workplaceKind = "plaza";
            for (const auto& service : role.workplaceServices) {
                std::vector<const registry::TownBuildingDefinition*> matches;
                for (const auto& building : town.buildings)
                    if (building.serviceType == service) matches.push_back(&building);
                if (matches.empty()) continue;
                npc.workplaceId =
                    matches[static_cast<std::size_t>(
                        rng.rangeInt(0, static_cast<int>(matches.size()) - 1))]->id;
                npc.workplaceKind = "building";
                break;
            }
            if (npc.workplaceId.empty() && role.id == "guard")
                npc.workplaceKind = "gate";

            // Organization resolution.
            std::string policy = role.organizationPolicy;
            if (townOverride != nullptr) {
                if (const auto found = townOverride->organizations.find(role.id);
                    found != townOverride->organizations.end())
                    policy = found->second;
            }
            if (policy == "auto") {
                if (!townOrganizations.empty())
                    npc.organizationId = townOrganizations[static_cast<std::size_t>(
                        rng.rangeInt(0, static_cast<int>(townOrganizations.size()) - 1))];
            } else if (!policy.empty()) {
                npc.organizationId = policy;
            }

            npc.homeId = residences.empty()
                ? ""
                : residences[static_cast<std::size_t>(index) % residences.size()];
            roster.push_back(std::move(npc));
        }
    }
    return roster;
}

} // namespace terra::systems
