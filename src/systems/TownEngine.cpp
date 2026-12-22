#include "TownEngine.h"

#include "systems/UtilitySkillEngine.h"

#include <algorithm>
#include <cmath>
#include <set>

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
        const int baseQuantity = std::max(1, balance_.town.restockQuantity);
        std::set<std::string> validKeys;
        for (const auto& building : town.buildings) {
            for (const auto& itemId : building.stockItemIds) {
                const std::string key = stockKey(building.id, itemId);
                validKeys.insert(key);
                if (!townStock.contains(key)) townStock[key] = baseQuantity;
            }
        }
        for (auto it = townStock.begin(); it != townStock.end();) {
            if (!validKeys.contains(it->first)) it = townStock.erase(it);
            else ++it;
        }
    }
    ensureExchange(state);
}

void TownEngine::ensureExchange(core::GameState& state) const {
    for (const auto& town : data_.towns()) {
        const auto* tier = data_.townTier(town.tierId);
        if (!tier || !tier->exchange.enabled) continue;
        auto& exchange = state.townExchange[town.id];
        if (exchange.goldReserve <= 0 && exchange.spiritStonesAvailable <= 0) {
            exchange.spiritStonesAvailable = tier->exchange.spiritStoneStock;
            exchange.goldReserve = tier->exchange.goldReserve;
            exchange.lastRestockDay = static_cast<long long>(state.world.day);
        }
    }
}

core::Price TownEngine::exchangeBuyPrice(const core::GameState& state,
                                         const std::string& townId) const {
    (void)state;
    const auto* town = this->town(townId);
    const auto* tier = town ? data_.townTier(town->tierId) : nullptr;
    if (!tier || !tier->exchange.enabled)
        return {0, core::Currency::Gold};
    const double raw = static_cast<double>(balance_.exchange.goldPerSpiritStone) *
        (1.0 + tier->exchange.buyPremium);
    return {std::max(1, static_cast<int>(std::ceil(raw))), core::Currency::Gold};
}

core::Price TownEngine::exchangeSellPrice(const core::GameState& state,
                                          const std::string& townId) const {
    (void)state;
    const auto* town = this->town(townId);
    const auto* tier = town ? data_.townTier(town->tierId) : nullptr;
    if (!tier || !tier->exchange.enabled)
        return {0, core::Currency::Gold};
    const double raw = static_cast<double>(balance_.exchange.goldPerSpiritStone) *
        (1.0 - tier->exchange.sellDiscount);
    return {std::max(0, static_cast<int>(std::floor(raw))), core::Currency::Gold};
}

bool TownEngine::buySpiritStones(core::GameState& state, const std::string& townId, int stones,
                                 std::string& message) const {
    if (stones <= 0) {
        message = "Choose a positive number of spirit stones.";
        return false;
    }
    if (stones > balance_.exchange.maximumStonesPerTransaction) {
        message = "That exceeds the exchange's per-transaction limit.";
        return false;
    }
    const auto* town = this->town(townId);
    const auto* tier = town ? data_.townTier(town->tierId) : nullptr;
    if (!town || !tier || !tier->exchange.enabled) {
        message = "There is no spirit-stone exchange in this town.";
        return false;
    }
    ensureExchange(state);
    auto& exchange = state.townExchange[townId];
    if (exchange.spiritStonesAvailable < stones) {
        message = "The exchange does not have that many spirit stones available.";
        return false;
    }
    const int price = exchangeBuyPrice(state, townId).amount;
    const int cost = price * stones;
    if (!core::pay(state.character, {cost, core::Currency::Gold})) {
        message = "Not enough gold for that exchange.";
        return false;
    }
    state.character.spiritStones += stones;
    exchange.spiritStonesAvailable -= stones;
    exchange.goldReserve += cost;
    message = "Bought " + std::to_string(stones) + " spirit stones for " +
        std::to_string(cost) + " gold.";
    return true;
}

bool TownEngine::sellSpiritStones(core::GameState& state, const std::string& townId, int stones,
                                  std::string& message) const {
    if (stones <= 0) {
        message = "Choose a positive number of spirit stones.";
        return false;
    }
    if (stones > balance_.exchange.maximumStonesPerTransaction) {
        message = "That exceeds the exchange's per-transaction limit.";
        return false;
    }
    const auto* town = this->town(townId);
    const auto* tier = town ? data_.townTier(town->tierId) : nullptr;
    if (!town || !tier || !tier->exchange.enabled) {
        message = "There is no spirit-stone exchange in this town.";
        return false;
    }
    if (state.character.spiritStones < stones) {
        message = "You do not have that many spirit stones.";
        return false;
    }
    ensureExchange(state);
    auto& exchange = state.townExchange[townId];
    const int payoutPerStone = exchangeSellPrice(state, townId).amount;
    const int payout = payoutPerStone * stones;
    if (exchange.goldReserve < payout) {
        message = "The exchange does not have enough gold reserve for that sale.";
        return false;
    }
    state.character.spiritStones -= stones;
    core::credit(state.character, {payout, core::Currency::Gold});
    exchange.spiritStonesAvailable += stones;
    exchange.goldReserve -= payout;
    message = "Sold " + std::to_string(stones) + " spirit stones for " +
        std::to_string(payout) + " gold.";
    return true;
}

int TownEngine::denominationStones(const std::string& itemId) {
    if (itemId == "spirit_stone_low") return 1;
    if (itemId == "spirit_stone_mid") return 10;
    if (itemId == "spirit_stone_high") return 100;
    if (itemId == "spirit_stone_supreme") return 1000;
    return 0;
}

bool TownEngine::convertDenomination(core::GameState& state, const std::string& townId,
                                     const std::string& fromItemId,
                                     const std::string& toItemId, int count,
                                     std::string& message) const {
    const auto* town = this->town(townId);
    const auto* tier = town ? data_.townTier(town->tierId) : nullptr;
    if (!town || !tier || !tier->exchange.enabled) {
        message = "Denominations change only at an exchange town.";
        return false;
    }
    const int fromRate = denominationStones(fromItemId);
    const int toRate = denominationStones(toItemId);
    if (fromRate <= 0 || toRate <= 0 || count <= 0) {
        message = "Choose valid spirit-stone denominations.";
        return false;
    }
    const int total = fromRate * count;
    if (total % toRate != 0) {
        message = "That conversion does not divide evenly.";
        return false;
    }
    const auto fromIt = items_.items().find(fromItemId);
    const auto toIt = items_.items().find(toItemId);
    if (fromIt == items_.items().end() || toIt == items_.items().end()) {
        message = "Unknown denomination item.";
        return false;
    }
    const auto* stack = state.character.inventory.stackFor(fromItemId);
    if (!stack || stack->quantity < count) {
        message = "Not enough of that denomination in the pack.";
        return false;
    }
    if (!state.character.inventory.remove(fromItemId, count, fromIt->second.weight)) {
        message = "Could not gather the denominations.";
        return false;
    }
    const int gained = total / toRate;
    if (!state.character.inventory.add(toIt->second, gained)) {
        state.character.inventory.add(fromIt->second, count);
        message = "The pack cannot hold the converted stones.";
        return false;
    }
    message = "Converted " + std::to_string(count) + "x " + fromIt->second.name + " into " +
        std::to_string(gained) + "x " + toIt->second.name + ".";
    return true;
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
    for (const auto& town : data_.towns()) {
        const auto* tier = data_.townTier(town.tierId);
        if (!tier || !tier->exchange.enabled) continue;
        auto& exchange = state.townExchange[town.id];
        if (state.world.day - exchange.lastRestockDay < tier->exchange.restockDays) continue;
        exchange.spiritStonesAvailable = tier->exchange.spiritStoneStock;
        exchange.goldReserve = tier->exchange.goldReserve;
        exchange.lastRestockDay = static_cast<long long>(state.world.day);
    }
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
        (1.0 + scarcity * balance_.town.scarcityPriceScale) *
        UtilitySkillEngine(data_, balance_).charmPriceFactor(character);
    return std::max(0, static_cast<int>(std::ceil(price)));
}

double TownEngine::eventDemandMultiplier(const core::GameState& state,
                                         const std::string& townId,
                                         const core::ItemDefinition& item) const {
    const auto pulse = state.townPulse.find(townId);
    if (pulse == state.townPulse.end() || pulse->second.activeEventKind.empty() ||
        state.world.day > pulse->second.eventExpiresDay)
        return 1.0;
    const auto kind = balance_.town.pulseEventDemandMultipliers.find(
        pulse->second.activeEventKind);
    if (kind == balance_.town.pulseEventDemandMultipliers.end()) return 1.0;
    const auto exact = kind->second.find(item.category);
    if (exact != kind->second.end()) return std::clamp(exact->second, 0.05, 5.0);
    const auto wildcard = kind->second.find("*");
    return wildcard == kind->second.end() ? 1.0 : std::clamp(wildcard->second, 0.05, 5.0);
}

int TownEngine::buyPrice(const core::GameState& state, const std::string& townId,
                         const core::Character& character,
                         const core::ItemDefinition& item, int remainingStock,
                         int baseStock) const {
    const double base = std::max(1, baseStock);
    const double scarcity = std::clamp((base - std::max(0, remainingStock)) / base, 0.0, 1.0);
    const double price = item.value * (1.0 - reputationDiscount(character)) *
        (1.0 + scarcity * balance_.town.scarcityPriceScale) *
        eventDemandMultiplier(state, townId, item) *
        specialtyMultiplier(townId, item) *
        UtilitySkillEngine(data_, balance_).charmPriceFactor(character);
    return std::max(0, static_cast<int>(std::ceil(price)));
}

int TownEngine::sellPrice(const core::Character& character, const core::ItemDefinition& item,
                          int remainingStock, int baseStock) const {
    const double base = std::max(1, baseStock);
    const double abundance = std::clamp(std::max(0, remainingStock) / base, 0.0, 1.0);
    const double fameFactor = std::clamp(
        1.0 + std::min(character.fame, 100) * 0.001 -
            std::min(character.notoriety, 100) * 0.002,
        0.5, 1.3);
    const double price = (item.value / 2.0) * (1.0 + reputationDiscount(character)) *
        (1.0 - abundance * balance_.town.abundanceSellScale) * fameFactor /
        UtilitySkillEngine(data_, balance_).charmPriceFactor(character);
    return std::max(0, static_cast<int>(std::floor(price)));
}

core::Price TownEngine::buyPriceQuote(const core::Character& character,
                                      const core::ItemDefinition& item,
                                      int remainingStock, int baseStock) const {
    return {buyPrice(character, item, remainingStock, baseStock), item.currency};
}

core::Price TownEngine::buyPriceQuote(const core::GameState& state,
                                      const std::string& townId,
                                      const core::Character& character,
                                      const core::ItemDefinition& item,
                                      int remainingStock, int baseStock) const {
    return {buyPrice(state, townId, character, item, remainingStock, baseStock),
        item.currency};
}

core::Price TownEngine::sellPriceQuote(const core::Character& character,
                                       const core::ItemDefinition& item) const {
    return {sellPrice(character, item), item.currency};
}

std::vector<std::string> TownEngine::buyCategoriesFor(
        const registry::TownBuildingDefinition& building) const {
    if (!building.buyCategories.empty()) return building.buyCategories;
    const std::string& type = building.serviceType;
    if (type == "general_store" || type == "market" || type == "spirit_market")
        return {"*"};
    if (type == "weaponsmith" || type == "spirit_forge")
        return {"weapon", "tool", "material"};
    if (type == "armorer")
        return {"armor", "tool", "material"};
    if (type == "alchemist")
        return {"pill", "ingredient", "material", "cauldron"};
    if (type == "spirit_vendor")
        return {"treasure", "pill", "manual", "material", "cauldron"};
    if (type == "library" || type == "method_shop")
        return {"manual", "training_manual", "material_codex", "combat_skill"};
    if (type == "tavern" || type == "farm")
        return {"food", "ingredient"};
    if (type == "clinic")
        return {"pill", "ingredient"};
    if (type == "exchange")
        return {"treasure"};
    return {"*"};
}

double TownEngine::buildingSellModifier(
        const registry::TownBuildingDefinition& building) const {
    if (building.sellPriceModifier > 0.0) return building.sellPriceModifier;
    const std::string& type = building.serviceType;
    if (type == "general_store") return 0.45;
    if (type == "market" || type == "spirit_market") return 0.6;
    if (type == "spirit_vendor") return 0.85;
    return 0.9;
}

bool TownEngine::buysCategory(const registry::TownBuildingDefinition& building,
                              const core::ItemDefinition& item,
                              std::string* reason) const {
    if (item.unique) {
        if (reason) *reason = "No merchant buys a unique artifact like " + item.name + ".";
        return false;
    }
    if (item.category == "currency") {
        if (reason) *reason = "Coins are currency, not trade goods.";
        return false;
    }
    if (building.serviceType == "general_store" || building.serviceType == "market") {
        if (item.category == "manual" || item.category == "training_manual" ||
            item.category == "material_codex" || item.category == "combat_skill") {
            if (reason) *reason = "The general store does not buy manuals or codices.";
            return false;
        }
    }
    const auto categories = buyCategoriesFor(building);
    const bool accepted = std::find(categories.begin(), categories.end(), "*") != categories.end() ||
        std::find(categories.begin(), categories.end(), item.category) != categories.end();
    if (!accepted && reason)
        *reason = building.name + " does not buy " + item.category + " goods.";
    return accepted;
}

core::Price TownEngine::sellPriceQuote(const core::Character& character,
                                       const core::ItemDefinition& item,
                                       const registry::TownBuildingDefinition& building) const {
    const int fair = sellPrice(character, item);
    const int adjusted = std::max(0, static_cast<int>(std::floor(
        fair * buildingSellModifier(building))));
    return {adjusted, item.currency};
}

double TownEngine::specialtyMultiplier(const std::string& townId,
                                       const core::ItemDefinition& item) const {
    const auto townIt = balance_.town.regionalSpecialties.find(townId);
    if (townIt == balance_.town.regionalSpecialties.end()) return 1.0;
    const auto categoryIt = townIt->second.find(item.category);
    if (categoryIt != townIt->second.end())
        return std::clamp(categoryIt->second, 0.05, 5.0);
    const auto wildcard = townIt->second.find("*");
    return wildcard == townIt->second.end() ? 1.0
        : std::clamp(wildcard->second, 0.05, 5.0);
}

core::Price TownEngine::sellPriceQuote(
        const core::GameState& state, const std::string& townId,
        const core::Character& character, const core::ItemDefinition& item,
        const registry::TownBuildingDefinition& building) const {
    (void)state;
    const core::Price base = sellPriceQuote(character, item, building);
    const int adjusted = std::max(0, static_cast<int>(std::floor(
        base.amount * specialtyMultiplier(townId, item))));
    return {adjusted, item.currency};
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
    // Jobs live at their source building/location/NPC; the town hall is a
    // civic office, not a global job board.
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
    std::string keeperId = building->npcId;
    if (const auto overrideIt =
            state.serviceKeeperOverrides.find(town.id + ":" + building->id);
        overrideIt != state.serviceKeeperOverrides.end())
        keeperId = overrideIt->second;
    const auto npc = std::find_if(state.world.npcs.begin(), state.world.npcs.end(),
        [&keeperId](const auto& entry) { return entry.persistentId == keeperId; });
    if (npc == state.world.npcs.end() || !npc->alive) {
        reason = "The service keeper is unavailable.";
        return false;
    }
    if (npc->character.needs.limitingFatigue() < balance_.town.serviceFatigueThreshold) {
        reason = npc->character.name + " is exhausted and cannot serve customers.";
        return false;
    }
    for (const auto& injury : npc->character.injuries) {
        if (injury.severity != core::InjurySeverity::Minor &&
            injury.healingHoursRemaining > 0.0) {
            reason = npc->character.name + " is convalescing from a " +
                std::string(core::injurySeverityId(injury.severity)) +
                " injury and cannot serve customers.";
            return false;
        }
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
    if (!building) {
        message = "That item is not sold here.";
        return false;
    }
    ensureStock(state);
    const bool listed = std::find(building->stockItemIds.begin(), building->stockItemIds.end(),
        itemId) != building->stockItemIds.end();
    const bool stocked = state.townStock[townId][stockKey(buildingId, itemId)] > 0;
    if (!listed && !stocked) {
        message = "That item is not sold here.";
        return false;
    }
    const auto* definition = item(itemId);
    if (!definition) {
        message = "That item is not registered.";
        return false;
    }
    if (std::find(building->acceptedCurrencies.begin(), building->acceptedCurrencies.end(),
            definition->currency) == building->acceptedCurrencies.end()) {
        message = "This merchant does not trade in " + std::string(core::currencyName(definition->currency)) + " goods.";
        return false;
    }
    ensureStock(state);
    const std::string key = stockKey(buildingId, itemId);
    int& available = state.townStock[townId][key];
    if (available <= 0) {
        message = definition->name + " is out of stock.";
        return false;
    }
    const auto price = buyPriceQuote(state, townId, state.character, *definition, available,
        balance_.town.restockQuantity);
    if (!core::pay(state.character, {price.amount, price.currency})) {
        message = "Not enough " + std::string(core::currencyName(price.currency)) + ".";
        return false;
    }
    if (!state.character.inventory.add(*definition, 1)) {
        core::credit(state.character, {price.amount, price.currency});
        message = "The pack cannot hold " + definition->name + ".";
        return false;
    }
    --available;
    message = "Bought " + definition->name + " for " + core::formatPrice(price) + ".";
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
    const auto gained = sellPriceQuote(character, *definition);
    core::credit(character, {gained.amount * soldQuantity, gained.currency});
    message = "Sold " + std::to_string(soldQuantity) + "x " + definition->name + " for " +
        core::formatCurrency({gained.amount * soldQuantity, gained.currency}) + ".";
    return true;
}

bool TownEngine::sell(core::GameState& state, const std::string& townId,
                      const std::string& buildingId, const std::string& identifier,
                      int quantity, std::string& message) const {
    if (quantity <= 0) {
        message = "Choose a positive quantity.";
        return false;
    }
    const auto* town = this->town(townId);
    if (!town) {
        message = "Unknown town.";
        return false;
    }
    const auto* building = findBuilding(*town, buildingId);
    if (!building) {
        message = "That merchant is not available.";
        return false;
    }
    const core::InventoryStack* target = state.character.inventory.stackFor(identifier);
    if (!target) {
        message = "That item is not in the inventory.";
        return false;
    }
    for (const auto& [slot, equippedId] : state.character.inventory.equipmentSlots) {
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
    if (std::find(building->acceptedCurrencies.begin(), building->acceptedCurrencies.end(),
            definition->currency) == building->acceptedCurrencies.end()) {
        message = "This merchant does not buy " +
            std::string(core::currencyName(definition->currency)) + " goods.";
        return false;
    }
    std::string refusal;
    if (!buysCategory(*building, *definition, &refusal)) {
        message = refusal;
        return false;
    }
    if (std::max(0, state.character.notoriety -
            UtilitySkillEngine(data_, balance_).concealmentLevel(state.character) * 10) >= 150 &&
        building->serviceType != "clinic" && building->serviceType != "tavern" &&
        building->serviceType != "exchange") {
        message = "The merchant refuses to trade with a wanted road robber.";
        return false;
    }
    const bool isInstance = !target->instanceId.empty();
    const int soldQuantity = isInstance ? 1 : quantity;
    const bool removed = isInstance
        ? state.character.inventory.removeInstance(target->instanceId, target->itemId,
            definition->weight)
        : state.character.inventory.remove(target->itemId, quantity, definition->weight);
    if (!removed) {
        message = "Not enough of that item to sell.";
        return false;
    }
    const auto gained = sellPriceQuote(state, townId, state.character, *definition, *building);
    core::credit(state.character, {gained.amount * soldQuantity, gained.currency});
    message = "Sold " + std::to_string(soldQuantity) + "x " + definition->name + " for " +
        core::formatCurrency({gained.amount * soldQuantity, gained.currency}) + ".";
    ensureStock(state);
    auto& stock = state.townStock[townId][stockKey(buildingId, definition->id)];
    stock = std::min(balance_.town.restockQuantity * 3, stock + soldQuantity);
    message += " The shelves are restocked a little.";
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
    const core::CurrencyAmount mealCost{static_cast<int>(std::lround(building->mealPrice)),
        building->mealCurrency};
    if (!core::pay(state.character, mealCost)) {
        message = "Not enough " + std::string(core::currencyName(building->mealCurrency)) +
            " for a meal.";
        return false;
    }
    if (!building->mealItemId.empty() && !item(building->mealItemId)) {
        core::credit(state.character, mealCost);
        message = "The meal is unavailable.";
        return false;
    }
    state.character.needs.hunger = std::clamp(state.character.needs.hunger -
        building->mealHungerReduction, 0.0, 100.0);
    message = "Ate a meal for " + core::formatCurrency(mealCost) + "; hunger reduced by " +
        std::to_string(building->mealHungerReduction) + ".";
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
    const core::CurrencyAmount lodgingCost{static_cast<int>(std::lround(building->lodgingPrice)),
        building->lodgingCurrency};
    if (!core::pay(state.character, lodgingCost)) {
        message = "Not enough " + std::string(core::currencyName(building->lodgingCurrency)) +
            " for lodging.";
        return false;
    }
    message = "Lodging paid for " + std::to_string(hours) + " hours (" +
        core::formatCurrency(lodgingCost) + ").";
    return true;
}

} // namespace terra::systems
