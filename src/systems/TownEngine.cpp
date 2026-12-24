#include "TownEngine.h"

#include "systems/UtilitySkillEngine.h"
#include "systems/MarketEngine.h"

#include <algorithm>
#include <cmath>
#include <limits>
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
    : data_(data), items_(items), balance_(balance), catalog_(data, items, &balance) {}

const registry::TownDefinition* TownEngine::town(const std::string& townId) const {
    for (const auto& town : data_.towns())
        if (town.id == townId) return &town;
    return nullptr;
}

const core::ItemDefinition* TownEngine::item(const std::string& itemId) const {
    const auto found = items_.items().find(itemId);
    return found == items_.items().end() ? nullptr : &found->second;
}

std::vector<std::string> TownEngine::stockedItemIds(
        const core::GameState& state, const std::string& townId,
        const registry::TownBuildingDefinition& building) {
    std::vector<std::string> result;
    std::set<std::string> seen;
    const auto add = [&](const std::string& itemId) {
        if (!itemId.empty() && seen.insert(itemId).second) result.push_back(itemId);
    };
    for (const auto& itemId : building.stockItemIds) add(itemId);
    if (const auto townIt = state.townAssortments.find(townId);
        townIt != state.townAssortments.end()) {
        if (const auto snapshotIt = townIt->second.find(building.id);
            snapshotIt != townIt->second.end()) {
            for (const auto& itemId : snapshotIt->second.itemIds) add(itemId);
        }
    }
    // Preserve legacy/stocked keys created before snapshots existed.
    if (const auto stockIt = state.townStock.find(townId); stockIt != state.townStock.end()) {
        const std::string prefix = building.id + ":";
        std::vector<std::string> keys;
        for (const auto& [key, quantity] : stockIt->second) {
            (void)quantity;
            if (key.starts_with(prefix)) keys.push_back(key);
        }
        std::sort(keys.begin(), keys.end());
        for (const auto& key : keys) add(key.substr(prefix.size()));
    }
    return result;
}

long long TownEngine::currentRestockEpoch(const core::GameState& state) const {
    const int interval = std::max(1, balance_.town.restockIntervalDays);
    return state.world.day / interval;
}

std::vector<std::string> TownEngine::generateAssortment(
        const registry::TownDefinition& town,
        const registry::TownBuildingDefinition& building,
        long long restockEpoch) const {
    const registry::ShopProfileDefinition* profile = !building.shopProfileId.empty()
        ? data_.shopProfile(building.shopProfileId)
        : data_.shopProfile(building.serviceType);
    if (profile == nullptr) return {};
    const auto* tier = data_.townTier(town.tierId);
    if (tier == nullptr) return {};

    ItemPoolFilter filter;
    filter.tierMin = profile->tierMin;
    filter.tierMax = profile->tierMax;
    filter.categories = profile->includeCategories;
    filter.goldPerSpiritStone = static_cast<double>(
        std::max(1, balance_.exchange.goldPerSpiritStone));
    filter.requireShopEligible = profile->requireShopEligible;
    filter.excludeUnique = true;
    filter.allowGenerated = profile->includeGenerated;
    filter.minBand = profile->minBand;
    filter.maxBand = profile->maxBand;
    filter.bandWeights = profile->bandWeights;
    filter.maxNormalizedValue = profile->maxNormalizedValue;

    if (const auto* base = data_.itemBudget(profile->itemBudgetId); base != nullptr) {
        if (base->tierMin > filter.tierMin) filter.tierMin = base->tierMin;
        if (base->tierMax < filter.tierMax) filter.tierMax = base->tierMax;
        if (filter.bandWeights.empty()) filter.bandWeights = base->bandWeights;
        if (filter.minBand.empty()) filter.minBand = base->minBand;
        if (filter.maxBand.empty()) filter.maxBand = base->maxBand;
        if (filter.maxNormalizedValue <= 0.0)
            filter.maxNormalizedValue = base->maxNormalizedValue;
        if (!base->categories.empty() && filter.categories.empty())
            filter.categories = base->categories;
    }
    filter.currencies = building.acceptedCurrencies;
    if (filter.currencies.empty()) filter.currencies.push_back(core::Currency::Gold);
    if (tier->spiritStoneAccess == "none") {
        filter.currencies.erase(std::remove(filter.currencies.begin(),
            filter.currencies.end(), core::Currency::SpiritStones), filter.currencies.end());
    }
    if (filter.currencies.empty()) return {};
    if (profile->capByTownTier) {
        filter.commonBandTierCap = tier->commonItemTierCap;
        filter.rareBandTierCap = tier->rareItemTierCap;
        filter.materialTierCap = tier->materialTierCap;
        // A town with no rare-item tier access must not stock rare or
        // legendary quality goods (e.g. a legendary manual in a starter
        // village library) even if the item's realm tier is 0.
        if (tier->rareItemTierCap <= 0 &&
            (filter.maxBand.empty() ||
             powerBandRank(filter.maxBand) > powerBandRank("common"))) {
            filter.maxBand = "common";
        }
    }
    for (const auto& excluded : profile->excludeCategories) {
        filter.categories.erase(std::remove(filter.categories.begin(),
            filter.categories.end(), excluded), filter.categories.end());
    }
    filter.excludedIds = building.stockItemIds;

    const int maxItems = std::max(0, profile->maxItems);
    if (maxItems <= 0) return {};
    const double stockScale = std::clamp(tier->stockMultiplier, 0.1, 4.0);
    const int desired = static_cast<int>(std::lround(maxItems * stockScale));
    const int count = std::clamp(desired, std::min(profile->minItems, maxItems), maxItems);
    if (count <= 0) return {};
    const std::uint64_t seed = ItemCatalog::stableHash(
        "shop|" + town.id + "|" + building.id + "|" + std::to_string(restockEpoch));
    return catalog_.select(filter, count, seed);
}

void TownEngine::ensureStock(core::GameState& state) const {
    const long long epoch = currentRestockEpoch(state);
    const int baseQuantity = std::max(1, balance_.town.restockQuantity);
    for (const auto& town : data_.towns()) {
        auto& townStock = state.townStock[town.id];
        std::set<std::string> validKeys;
        for (const auto& building : town.buildings) {
            auto& snapshot = state.townAssortments[town.id][building.id];
            if (snapshot.generatedDay < 0) {
                snapshot.restockEpoch = epoch;
                snapshot.generatedDay = state.world.day;
                snapshot.itemIds = generateAssortment(town, building, snapshot.restockEpoch);
            }
            for (const auto& itemId : building.stockItemIds) {
                const std::string key = stockKey(building.id, itemId);
                validKeys.insert(key);
                if (!townStock.contains(key)) townStock[key] = baseQuantity;
            }
            for (const auto& itemId : snapshot.itemIds) {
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
    const auto* town = this->town(townId);
    const auto* tier = town ? data_.townTier(town->tierId) : nullptr;
    if (!tier || !tier->exchange.enabled)
        return {0, core::Currency::Gold};
    double raw = static_cast<double>(balance_.exchange.goldPerSpiritStone) *
        (1.0 + tier->exchange.buyPremium) *
        MarketEngine::exchangeBuyMultiplier(state, townId, *tier);
    return {std::max(1, static_cast<int>(std::ceil(raw))), core::Currency::Gold};
}

core::Price TownEngine::exchangeSellPrice(const core::GameState& state,
                                          const std::string& townId) const {
    const auto* town = this->town(townId);
    const auto* tier = town ? data_.townTier(town->tierId) : nullptr;
    if (!tier || !tier->exchange.enabled)
        return {0, core::Currency::Gold};
    const double raw = static_cast<double>(balance_.exchange.goldPerSpiritStone) *
        (1.0 - tier->exchange.sellDiscount) *
        MarketEngine::exchangeSellMultiplier(state, townId, *tier);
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
    const long long epoch = currentRestockEpoch(state);
    const int baseQuantity = std::max(1, balance_.town.restockQuantity);
    for (const auto& town : data_.towns()) {
        auto& townStock = state.townStock[town.id];
        std::set<std::string> validKeys;
        for (const auto& building : town.buildings) {
            auto& snapshot = state.townAssortments[town.id][building.id];
            if (snapshot.restockEpoch != epoch) {
                snapshot.restockEpoch = epoch;
                snapshot.generatedDay = state.world.day;
                snapshot.itemIds = generateAssortment(town, building, epoch);
            }
            const auto topUp = [&](const std::string& itemId) {
                const std::string key = stockKey(building.id, itemId);
                validKeys.insert(key);
                int& quantity = townStock[key];
                quantity = std::max(quantity, baseQuantity);
            };
            for (const auto& itemId : building.stockItemIds) topUp(itemId);
            for (const auto& itemId : snapshot.itemIds) topUp(itemId);
        }
        for (auto it = townStock.begin(); it != townStock.end();) {
            if (!validKeys.contains(it->first)) it = townStock.erase(it);
            else ++it;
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
        MarketEngine::priceMultiplier(state, townId, item) *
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
        base.amount * specialtyMultiplier(townId, item) *
        MarketEngine::priceMultiplier(state, townId, item))));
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

int TownEngine::buyBulkQuote(const core::GameState& state, const std::string& townId,
                             const core::Character& character,
                             const core::ItemDefinition& item, const std::string& buildingId,
                             int quantity) const {
    if (quantity <= 0) return -1;
    const auto stockTown = state.townStock.find(townId);
    if (stockTown == state.townStock.end()) return -1;
    const auto stock = stockTown->second.find(stockKey(buildingId, item.id));
    if (stock == stockTown->second.end() || stock->second < quantity) return -1;
    // Each unit is priced against the shelf level it would leave behind, so a
    // bulk buy matches buying one at a time.
    long long total = 0;
    for (int taken = 0; taken < quantity; ++taken) {
        const auto unit = buyPriceQuote(state, townId, character, item,
            stock->second - taken, balance_.town.restockQuantity);
        total += unit.amount;
        if (total > std::numeric_limits<int>::max()) return -1;
    }
    return static_cast<int>(total);
}

int TownEngine::buyAffordableQuantity(const core::GameState& state, const std::string& townId,
                                      const core::Character& character,
                                      const core::ItemDefinition& item,
                                      const std::string& buildingId, int wanted,
                                      int& totalPrice) const {
    totalPrice = -1;
    if (wanted <= 0) return 0;
    const auto stockTown = state.townStock.find(townId);
    if (stockTown == state.townStock.end()) return 0;
    const auto stockIt = stockTown->second.find(stockKey(buildingId, item.id));
    if (stockIt == stockTown->second.end() || stockIt->second <= 0) return 0;
    const int cap = std::min(wanted, stockIt->second);
    const int purseAmount = core::purse(character, item.currency);
    // Unit prices are non-decreasing as the shelf empties, so the affordable
    // count is found by accumulating unit quotes until the purse runs out.
    long long running = 0;
    int affordable = 0;
    for (int taken = 0; taken < cap; ++taken) {
        const auto unit = buyPriceQuote(state, townId, character, item,
            stockIt->second - taken, balance_.town.restockQuantity);
        if (running + unit.amount > purseAmount) break;
        running += unit.amount;
        affordable = taken + 1;
    }
    if (affordable > 0) totalPrice = static_cast<int>(running);
    return affordable;
}

bool TownEngine::buy(core::GameState& state, const std::string& townId,
                     const std::string& buildingId, const std::string& itemId,
                     std::string& message) const {
    return buy(state, townId, buildingId, itemId, 1, message);
}

bool TownEngine::buy(core::GameState& state, const std::string& townId,
                     const std::string& buildingId, const std::string& itemId, int quantity,
                     std::string& message) const {
    if (quantity <= 0) {
        message = "Choose a positive quantity.";
        return false;
    }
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
    const auto listedIds = stockedItemIds(state, townId, *building);
    const bool listed = std::find(listedIds.begin(), listedIds.end(), itemId) != listedIds.end();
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
    if (available < quantity) {
        message = quantity == 1 ? definition->name + " is out of stock."
            : "Only " + std::to_string(available) + "x " + definition->name + " in stock.";
        return false;
    }
    const int totalPrice = buyBulkQuote(state, townId, state.character, *definition,
        buildingId, quantity);
    if (totalPrice < 0) {
        message = definition->name + " is out of stock.";
        return false;
    }
    core::Price price{totalPrice, definition->currency};
    const core::CurrencyAmount total{totalPrice, definition->currency};
    if (!core::pay(state.character, total)) {
        message = "Not enough " + std::string(core::currencyName(price.currency)) + ".";
        return false;
    }
    if (!state.character.inventory.add(*definition, quantity)) {
        core::credit(state.character, total);
        message = "The pack cannot hold " +
            (quantity > 1 ? std::to_string(quantity) + "x " : std::string{}) +
            definition->name + ".";
        return false;
    }
    available -= quantity;
    MarketEngine::recordPlayerTrade(state, townId, *definition, quantity, true);
    message = "Bought " + (quantity > 1 ? std::to_string(quantity) + "x " : std::string{}) +
        definition->name + " for " + core::formatPrice(price) + ".";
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
    // Crafted instances are valued from their final instance data, not the
    // base template. Unidentified results cannot be sold as known goods.
    core::ItemDefinition effective = *definition;
    if (!target->instanceId.empty()) {
        const auto found = std::find_if(state.crafting.craftedItems.begin(),
            state.crafting.craftedItems.end(),
            [&target](const core::CraftedItemInstance& crafted) {
                return crafted.instanceId == target->instanceId;
            });
        if (found == state.crafting.craftedItems.end()) {
            message = "That crafted item record is missing.";
            return false;
        }
        if (found->unidentified) {
            message = "Appraise that crafted item before selling it.";
            return false;
        }
        if (found->value > 0) effective.value = found->value;
        effective.tier = found->tier;
        effective.rarity = found->rarity;
        effective.name = found->name.empty() ? effective.name : found->name;
    }
    definition = &effective;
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
    MarketEngine::recordPlayerTrade(state, townId, *definition, soldQuantity, false);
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
