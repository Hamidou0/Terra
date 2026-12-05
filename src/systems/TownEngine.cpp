#include "TownEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {
const registry::TownBuildingDefinition* findBuilding(const registry::TownDefinition& town,
                                                     const std::string& buildingId) {
    const auto found = std::find_if(town.buildings.begin(), town.buildings.end(),
        [&buildingId](const auto& building) { return building.id == buildingId; });
    return found == town.buildings.end() ? nullptr : &*found;
}

std::string stockKey(const std::string& buildingId, const std::string& itemId) {
    return buildingId + ":" + itemId;
}
}

TownEngine::TownEngine(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                       const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance) {}

const registry::TownDefinition* TownEngine::town(const std::string& townId) const {
    for (const auto& town : data_.towns())
        if (town.id == townId) return &town;
    return nullptr;
}

const core::ItemDefinition* TownEngine::item(const std::string& itemId) const {
    const auto found = items_.items().find(itemId);
    return found == items_.items().end() ? nullptr : &found->second;
}

void TownEngine::ensureStock(core::GameState& state) const {
    for (const auto& town : data_.towns()) {
        auto& townStock = state.townStock[town.id];
        for (const auto& building : town.buildings) {
            for (const auto& itemId : building.stockItemIds) {
                const std::string key = stockKey(building.id, itemId);
                if (!townStock.contains(key)) townStock[key] = 3;
            }
        }
    }
}

bool TownEngine::restockIfDue(core::GameState& state) const {
    if (balance_.town.restockIntervalDays <= 0) return false;
    if (state.world.day - state.townLastRestockDay < balance_.town.restockIntervalDays)
        return false;
    ensureStock(state);
    for (const auto& town : data_.towns()) {
        auto& townStock = state.townStock[town.id];
        for (const auto& building : town.buildings) {
            for (const auto& itemId : building.stockItemIds) {
                int& quantity = townStock[stockKey(building.id, itemId)];
                quantity = std::max(quantity, balance_.town.restockQuantity);
            }
        }
    }
    state.townLastRestockDay = static_cast<int>(state.world.day);
    return true;
}

double TownEngine::reputationDiscount(const core::Character& character) const {
    double best = 0.0;
    for (const auto& membership : character.society.memberships)
        best = std::max(best, membership.reputation);
    return std::clamp(best * balance_.town.reputationDiscountPerPoint,
        0.0, balance_.town.maximumReputationDiscount);
}

int TownEngine::buyPrice(const core::Character& character,
                         const core::ItemDefinition& item) const {
    return buyPrice(character, item, balance_.town.restockQuantity,
        balance_.town.restockQuantity);
}

int TownEngine::sellPrice(const core::Character& character,
                          const core::ItemDefinition& item) const {
    return sellPrice(character, item, balance_.town.restockQuantity,
        balance_.town.restockQuantity);
}

int TownEngine::buyPrice(const core::Character& character, const core::ItemDefinition& item,
                         int remainingStock, int baseStock) const {
    const double base = std::max(1, baseStock);
    const double scarcity = std::clamp((base - std::max(0, remainingStock)) / base, 0.0, 1.0);
    const double price = item.value * (1.0 - reputationDiscount(character)) *
        (1.0 + scarcity * balance_.town.scarcityPriceScale);
    return std::max(0, static_cast<int>(std::lround(price)));
}

int TownEngine::sellPrice(const core::Character& character, const core::ItemDefinition& item,
                          int remainingStock, int baseStock) const {
    const double base = std::max(1, baseStock);
    const double abundance = std::clamp(std::max(0, remainingStock) / base, 0.0, 1.0);
    const double price = (item.value / 2.0) * (1.0 + reputationDiscount(character)) *
        (1.0 - abundance * balance_.town.abundanceSellScale);
    return std::max(0, static_cast<int>(std::lround(price)));
}

int TownEngine::currentHour(const core::GameState& state) const {
    double hours = std::fmod(state.hoursIntoDay, 24.0);
    if (hours < 0.0) hours += 24.0;
    return static_cast<int>(std::floor(hours));
}

const registry::TownBuildingDefinition* TownEngine::townBuilding(
        const registry::TownDefinition& town, const std::string& buildingId) const {
    return findBuilding(town, buildingId);
}

const registry::TownNpcDefinition* TownEngine::townNpc(
        const registry::TownDefinition& town, const std::string& npcId) const {
    const auto found = std::find_if(town.npcs.begin(), town.npcs.end(),
        [&npcId](const auto& npc) { return npc.id == npcId; });
    return found == town.npcs.end() ? nullptr : &*found;
}

std::vector<std::string> TownEngine::activityIdsForBuilding(
        const registry::TownDefinition& town, const std::string& buildingId) const {
    std::vector<std::string> result;
    const auto* building = findBuilding(town, buildingId);
    if (!building) return result;
    const auto definition = std::find_if(data_.buildings().begin(), data_.buildings().end(),
        [&building](const auto& entry) { return entry.id == building->buildingId; });
    if (definition != data_.buildings().end())
        result = definition->serviceActivityIds;
    for (const auto& activityId : building->activityIds) {
        if (std::find(result.begin(), result.end(), activityId) == result.end())
            result.push_back(activityId);
    }
    return result;
}

std::vector<std::string> TownEngine::activityIdsForNpc(
        const registry::TownDefinition& town, const std::string& npcId) const {
    const auto* npc = townNpc(town, npcId);
    return npc ? npc->offeredActivityIds : std::vector<std::string>{};
}

bool TownEngine::npcWorking(const core::GameState& state, const core::Npc& npc) const {
    (void)state;
    if (!npc.alive) return false;
    if (npc.workplaceId.empty()) return true;
    return npc.currentLocationId == npc.workplaceId;
}

bool TownEngine::serviceAvailable(const core::GameState& state, const registry::TownDefinition& town,
                                  const std::string& buildingId, std::string& reason) const {
    const auto* building = findBuilding(town, buildingId);
    if (!building) {
        reason = "That service is not available.";
        return false;
    }
    if (building->npcId.empty()) return true;
    const auto npc = std::find_if(state.world.npcs.begin(), state.world.npcs.end(),
        [&building](const auto& entry) { return entry.persistentId == building->npcId; });
    if (npc == state.world.npcs.end() || !npc->alive) {
        reason = "The service keeper is unavailable.";
        return false;
    }
    if (npc->character.needs.limitingFatigue() < 5.0) {
        reason = npc->character.name + " is exhausted and cannot serve customers.";
        return false;
    }
    const int hour = currentHour(state);
    const bool available = npc->workStartHour <= npc->workEndHour
        ? hour >= npc->workStartHour && hour < npc->workEndHour
        : hour >= npc->workStartHour || hour < npc->workEndHour;
    if (!available) {
        reason = npc->character.name + " is away; expected back at " +
            std::to_string(npc->workStartHour) + ":00.";
        if (!npc->dialogue.empty()) reason += " \"" + npc->dialogue + "\"";
        return false;
    }
    return true;
}

bool TownEngine::buy(core::GameState& state, const std::string& townId,
                     const std::string& buildingId, const std::string& itemId,
                     std::string& message) const {
    const auto* townDefinition = town(townId);
    if (!townDefinition) {
        message = "Unknown town.";
        return false;
    }
    std::string availability;
    if (!serviceAvailable(state, *townDefinition, buildingId, availability)) {
        message = availability;
        return false;
    }
    const auto* building = findBuilding(*townDefinition, buildingId);
    if (!building || std::find(building->stockItemIds.begin(), building->stockItemIds.end(), itemId) ==
        building->stockItemIds.end()) {
        message = "That item is not sold here.";
        return false;
    }
    const auto* definition = item(itemId);
    if (!definition) {
        message = "That item is not registered.";
        return false;
    }
    ensureStock(state);
    const std::string key = stockKey(buildingId, itemId);
    int& available = state.townStock[townId][key];
    if (available <= 0) {
        message = definition->name + " is out of stock.";
        return false;
    }
    const int price = buyPrice(state.character, *definition, available,
        balance_.town.restockQuantity);
    if (state.character.spiritStones < price) {
        message = "Not enough spirit stones.";
        return false;
    }
    if (!state.character.inventory.add(*definition, 1)) {
        message = "The pack cannot hold " + definition->name + ".";
        return false;
    }
    state.character.spiritStones -= price;
    --available;
    message = "Bought " + definition->name + " for " + std::to_string(price) +
        " spirit stones.";
    return true;
}

bool TownEngine::sell(core::Character& character, const std::string& identifier, int quantity,
                      std::string& message) const {
    if (quantity <= 0) {
        message = "Choose a positive quantity.";
        return false;
    }
    const core::InventoryStack* target = character.inventory.stackFor(identifier);
    if (!target) {
        message = "That item is not in the inventory.";
        return false;
    }
    for (const auto& [slot, equippedId] : character.inventory.equipmentSlots) {
        (void)slot;
        if (equippedId == identifier || equippedId == target->itemId) {
            message = "Unequip that item before selling it.";
            return false;
        }
    }
    const auto* definition = item(target->itemId);
    if (!definition) {
        message = "That item is not registered.";
        return false;
    }
    const bool isInstance = !target->instanceId.empty();
    const int soldQuantity = isInstance ? 1 : quantity;
    const bool removed = isInstance
        ? character.inventory.removeInstance(target->instanceId, target->itemId, definition->weight)
        : character.inventory.remove(target->itemId, quantity, definition->weight);
    if (!removed) {
        message = "Not enough of that item to sell.";
        return false;
    }
    const int gained = sellPrice(character, *definition) * soldQuantity;
    character.spiritStones += gained;
    message = "Sold " + std::to_string(soldQuantity) + "x " + definition->name + " for " +
        std::to_string(gained) + " spirit stones.";
    return true;
}

bool TownEngine::buyMeal(core::GameState& state, const std::string& townId,
                         const std::string& buildingId, std::string& message) const {
    const auto* townDefinition = town(townId);
    if (!townDefinition) {
        message = "Unknown town.";
        return false;
    }
    std::string availability;
    if (!serviceAvailable(state, *townDefinition, buildingId, availability)) {
        message = availability;
        return false;
    }
    const auto* building = findBuilding(*townDefinition, buildingId);
    if (!building || building->serviceType != "tavern") {
        message = "That is not a tavern.";
        return false;
    }
    if (state.character.spiritStones < building->mealPrice) {
        message = "Not enough spirit stones for a meal.";
        return false;
    }
    if (!building->mealItemId.empty() && !item(building->mealItemId)) {
        message = "The meal is unavailable.";
        return false;
    }
    state.character.spiritStones -= static_cast<int>(std::lround(building->mealPrice));
    state.character.needs.hunger = std::clamp(state.character.needs.hunger -
        building->mealHungerReduction, 0.0, 100.0);
    message = "Ate a meal; hunger reduced by " + std::to_string(building->mealHungerReduction) + ".";
    return true;
}

bool TownEngine::buyLodging(core::GameState& state, const std::string& townId,
                            const std::string& buildingId, int hours, std::string& message) const {
    const auto* townDefinition = town(townId);
    if (!townDefinition) {
        message = "Unknown town.";
        return false;
    }
    std::string availability;
    if (!serviceAvailable(state, *townDefinition, buildingId, availability)) {
        message = availability;
        return false;
    }
    const auto* building = findBuilding(*townDefinition, buildingId);
    if (!building || building->serviceType != "tavern") {
        message = "That is not a tavern.";
        return false;
    }
    if (hours <= 0) hours = building->lodgingHours;
    if (state.character.spiritStones < building->lodgingPrice) {
        message = "Not enough spirit stones for lodging.";
        return false;
    }
    state.character.spiritStones -= static_cast<int>(std::lround(building->lodgingPrice));
    message = "Lodging paid for " + std::to_string(hours) + " hours.";
    return true;
}

} // namespace terra::systems
