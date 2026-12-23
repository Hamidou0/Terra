#include "MarketEngine.h"

#include "systems/ItemCatalog.h"
#include "systems/QuestEngine.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace terra::systems {
namespace {

std::uint64_t seedFromString(const std::string& text) {
    return ItemCatalog::stableHash(text);
}

core::MarketCategoryState& categoryState(core::TownMarketState& market,
                                         const std::string& category) {
    auto& state = market.categories[category];
    state.supply = std::clamp(state.supply, 0.25, 4.0);
    state.demand = std::clamp(state.demand, 0.25, 4.0);
    state.pressure = std::clamp(std::pow(state.demand / std::max(0.25, state.supply), 0.35),
                                0.65, 1.75);
    return state;
}

const core::MarketCategoryState* findCategory(const core::GameState& state,
                                              const std::string& townId,
                                              const std::string& category) {
    const auto town = state.townMarkets.find(townId);
    if (town == state.townMarkets.end()) return nullptr;
    const auto found = town->second.categories.find(category);
    return found == town->second.categories.end() ? nullptr : &found->second;
}

const registry::TownDefinition* townFor(const registry::GameDataRegistry& data,
                                        const std::string& townId) {
    for (const auto& town : data.towns())
        if (town.id == townId) return &town;
    return nullptr;
}

core::Npc* findNpc(core::GameState& state, const std::string& id) {
    for (auto& npc : state.world.npcs)
        if (npc.persistentId == id) return &npc;
    return nullptr;
}

const core::Npc* findNpc(const core::GameState& state, const std::string& id) {
    for (const auto& npc : state.world.npcs)
        if (npc.persistentId == id) return &npc;
    return nullptr;
}

void creditBidder(core::GameState& state, const std::string& bidderId, int amount) {
    if (amount <= 0) return;
    if (bidderId.empty() || bidderId == "player") {
        if (bidderId == "player") core::credit(state.character, {amount, core::Currency::Gold});
        return;
    }
    if (auto* npc = findNpc(state, bidderId))
        core::credit(npc->character, {amount, core::Currency::Gold});
}

bool debitBidder(core::GameState& state, const std::string& bidderId, int amount) {
    if (amount <= 0) return true;
    if (bidderId == "player")
        return core::pay(state.character, {amount, core::Currency::Gold});
    if (auto* npc = findNpc(state, bidderId))
        return core::pay(npc->character, {amount, core::Currency::Gold});
    return false;
}

bool addItem(core::GameState& state, const registry::ItemRegistry& items,
             const std::string& itemId, int quantity) {
    if (quantity <= 0) return true;
    const auto found = items.items().find(itemId);
    if (found == items.items().end()) return false;
    return state.character.inventory.add(found->second, quantity);
}

void refreshPressure(core::TownMarketState& market, const std::string& category) {
    auto& entry = categoryState(market, category);
    (void)entry;
}

std::string reasonFor(const core::GameState& state, const std::string& townId,
                      const core::ItemDefinition& item) {
    const auto* entry = findCategory(state, townId, item.category);
    const auto town = state.townMarkets.find(townId);
    const double itemPressure = town != state.townMarkets.end()
        ? [&] {
            const auto found = town->second.itemPressure.find(item.id);
            return found == town->second.itemPressure.end() ? 1.0 : found->second;
        }() : 1.0;
    if (entry != nullptr && entry->pressure > 1.08)
        return "scarce here (recent buying / shortage)";
    if (entry != nullptr && entry->pressure < 0.92)
        return "well supplied (recent selling / caravan arrival)";
    if (itemPressure > 1.08) return "notable demand";
    if (itemPressure < 0.92) return "locally abundant";
    return "steady local market";
}

std::string pickCaravanCargo(const registry::GameDataRegistry& data,
                             const registry::ItemRegistry& items,
                             const ItemCatalog& catalog,
                             const core::GameState& state,
                             const std::string& originId,
                             const std::string& destinationId) {
    (void)data;
    ItemPoolFilter filter;
    filter.tierMin = 0;
    filter.tierMax = 1;
    filter.categories = {"food", "ingredient", "material", "tool"};
    filter.currencies = {core::Currency::Gold};
    filter.minBand = "bad";
    filter.maxBand = "rare";
    filter.maxNormalizedValue = 600.0;
    filter.requireShopEligible = true;
    filter.excludeUnique = true;
    filter.goldPerSpiritStone = catalog.defaultGoldPerSpiritStone();
    // Prefer categories that are scarce at the destination.
    const auto destMarket = state.townMarkets.find(destinationId);
    if (destMarket != state.townMarkets.end()) {
        for (const auto& [category, entry] : destMarket->second.categories) {
            if (entry.pressure <= 1.10) continue;
            if (std::find(filter.categories.begin(), filter.categories.end(), category) !=
                filter.categories.end()) {
                filter.categories = {category};
                break;
            }
        }
    }
    const std::uint64_t seed = ItemCatalog::stableHash(
        "caravan-cargo|" + originId + "|" + destinationId + "|" +
        std::to_string(state.world.day) + "|" + std::to_string(state.nextMarketId));
    const auto picked = catalog.select(filter, 1, seed);
    if (picked.empty()) return {};
    const auto found = items.items().find(picked.front());
    return found == items.items().end() ? std::string{} : picked.front();
}

} // namespace

double MarketEngine::priceMultiplier(const core::GameState& state,
                                     const std::string& townId,
                                     const core::ItemDefinition& item) {
    const auto* category = findCategory(state, townId, item.category);
    double pressure = category != nullptr ? category->pressure : 1.0;
    const auto town = state.townMarkets.find(townId);
    if (town != state.townMarkets.end()) {
        const auto itemFound = town->second.itemPressure.find(item.id);
        if (itemFound != town->second.itemPressure.end())
            pressure = pressure * 0.6 + itemFound->second * 0.4;
    }
    return std::clamp(pressure, 0.65, 1.75);
}

std::string MarketEngine::priceReason(const core::GameState& state,
                                      const std::string& townId,
                                      const core::ItemDefinition& item) {
    return reasonFor(state, townId, item);
}

void MarketEngine::recordPlayerTrade(core::GameState& state, const std::string& townId,
                                     const core::ItemDefinition& item, int quantity,
                                     bool playerBought) {
    if (quantity <= 0 || townId.empty()) return;
    auto& market = state.townMarkets[townId];
    auto& entry = categoryState(market, item.category);
    const double delta = std::min(1.5, 0.04 * static_cast<double>(quantity));
    if (playerBought) {
        entry.demand = std::clamp(entry.demand + delta, 0.25, 4.0);
        entry.supply = std::clamp(entry.supply - delta * 0.15, 0.25, 4.0);
    } else {
        entry.supply = std::clamp(entry.supply + delta, 0.25, 4.0);
        entry.demand = std::clamp(entry.demand - delta * 0.08, 0.25, 4.0);
    }
    categoryState(market, item.category);
    auto& itemPressure = market.itemPressure[item.id];
    if (itemPressure <= 0.0) itemPressure = 1.0;
    itemPressure = std::clamp(itemPressure + (playerBought ? delta * 0.35 : -delta * 0.30),
                              0.70, 1.60);
}

std::vector<std::string> MarketEngine::advanceDay(
        core::GameState& state, const registry::GameDataRegistry& data,
        const registry::ItemRegistry& items, const ItemCatalog& catalog,
        const config::BalanceConfig& balance) {
    std::vector<std::string> messages;

    // 1. Decay pressure and publish compact price history.
    for (auto& [townId, market] : state.townMarkets) {
        for (auto& [category, entry] : market.categories) {
            entry.supply += (1.0 - entry.supply) * 0.08;
            entry.demand += (1.0 - entry.demand) * 0.08;
            entry.supply = std::clamp(entry.supply, 0.25, 4.0);
            entry.demand = std::clamp(entry.demand, 0.25, 4.0);
            entry.pressure = std::clamp(
                std::pow(entry.demand / std::max(0.25, entry.supply), 0.35), 0.65, 1.75);
            market.history.push_back({state.world.day, category, entry.pressure});
        }
        for (auto it = market.itemPressure.begin(); it != market.itemPressure.end();) {
            it->second += (1.0 - it->second) * 0.10;
            if (std::abs(it->second - 1.0) < 0.01) it = market.itemPressure.erase(it);
            else ++it;
        }
        if (market.history.size() > 90) {
            market.history.erase(market.history.begin(),
                market.history.begin() + static_cast<long>(market.history.size() - 90));
        }
        market.lastDecayDay = state.world.day;
    }

    // 2. Advance existing caravans and occasionally dispatch new ones.
    for (auto& caravan : state.caravans) {
        if (caravan.status != "traveling" || state.world.day < caravan.arriveDay) continue;
        caravan.status = "arrived";
        auto& market = state.townMarkets[caravan.destinationTownId];
        for (const auto& cargo : caravan.cargo) {
            const auto found = items.items().find(cargo.itemId);
            if (found == items.items().end()) continue;
            auto& category = categoryState(market, found->second.category);
            category.supply = std::clamp(category.supply + 0.07 * std::max(1, cargo.quantity),
                                         0.25, 4.0);
            categoryState(market, found->second.category);
            // Top up only already-present shelf keys. We never reroll the
            // current assortment snapshot; new goods enter at next restock.
            auto stockTown = state.townStock.find(caravan.destinationTownId);
            if (stockTown != state.townStock.end()) {
                const std::string suffix = ":" + cargo.itemId;
                for (auto& [key, quantity] : stockTown->second)
                    if (key.size() > suffix.size() &&
                        key.compare(key.size() - suffix.size(), suffix.size(), suffix) == 0)
                        quantity += std::max(1, cargo.quantity / 2);
            }
        }
        messages.push_back("A caravan from " + caravan.originTownId + " reaches " +
            caravan.destinationTownId + " with " + std::to_string(caravan.cargo.size()) +
            " tracked cargo lines.");
    }
    state.caravans.erase(std::remove_if(state.caravans.begin(), state.caravans.end(),
        [&state](const core::CaravanState& caravan) {
            return caravan.status == "arrived" && state.world.day > caravan.arriveDay + 2;
        }), state.caravans.end());

    if (state.world.day > 0 && state.world.day % 2 == 0) {
        const auto& towns = data.towns();
        if (towns.size() >= 2) {
            const std::uint64_t seed = ItemCatalog::stableHash(
                "caravan-dispatch|" + std::to_string(state.world.day) + "|" +
                std::to_string(state.nextMarketId));
            const std::size_t originIndex = static_cast<std::size_t>(seed % towns.size());
            const std::size_t destIndex = static_cast<std::size_t>(
                (seed / 17u + 1u) % towns.size());
            if (originIndex != destIndex) {
                std::string message;
                if (dispatchCaravan(state, data, items, catalog,
                        towns[originIndex].id, towns[destIndex].id, message))
                    messages.push_back(message);
            }
        }
    }

    // 3. Buy orders: expire old orders and keep a small deterministic board.
    for (auto& [townId, orders] : state.buyOrders) {
        for (auto& order : orders) {
            if (!order.fulfilled && !order.expired && state.world.day > order.expiresDay)
                order.expired = true;
        }
        orders.erase(std::remove_if(orders.begin(), orders.end(),
            [&state](const core::BuyOrderState& order) {
                return (order.fulfilled || order.expired) &&
                    state.world.day > order.expiresDay + 2;
            }), orders.end());
        int open = 0;
        for (const auto& order : orders)
            if (!order.fulfilled && !order.expired) ++open;
        for (int slot = open; slot < 2; ++slot) {
            const auto& town = data.towns();
            const auto foundTown = std::find_if(town.begin(), town.end(),
                [&townId](const auto& entry) { return entry.id == townId; });
            if (foundTown == town.end()) continue;
            ItemPoolFilter filter;
            filter.tierMin = 0;
            filter.tierMax = 1;
            filter.categories = {"food", "ingredient", "material", "tool"};
            filter.currencies = {core::Currency::Gold};
            filter.maxNormalizedValue = 400.0;
            filter.goldPerSpiritStone = catalog.defaultGoldPerSpiritStone();
            // Prefer scarce categories.
            for (const auto& [category, entry] : state.townMarkets[townId].categories)
                if (entry.pressure > 1.08 &&
                    std::find(filter.categories.begin(), filter.categories.end(), category) !=
                        filter.categories.end()) {
                    filter.categories = {category};
                    break;
                }
            const auto picked = catalog.select(filter, 1,
                ItemCatalog::stableHash("buyorder|" + townId + "|" +
                    std::to_string(state.world.day) + "|" + std::to_string(slot) + "|" +
                    std::to_string(state.nextMarketId)));
            if (picked.empty()) continue;
            const auto itemFound = items.items().find(picked.front());
            if (itemFound == items.items().end()) continue;
            const auto& item = itemFound->second;
            if (item.value <= 0) continue;
            core::BuyOrderState order;
            order.id = "order_" + std::to_string(state.nextMarketId++);
            order.townId = townId;
            order.category = item.category;
            order.itemId = item.id;
            order.quantity = 1 + static_cast<int>((seedFromString(order.id) % 4u));
            order.remaining = order.quantity;
            order.unitPrice = std::max(1, static_cast<int>(std::ceil(
                static_cast<double>(item.value) * priceMultiplier(state, townId, item) * 1.15)));
            order.currency = core::Currency::Gold;
            order.expiresDay = state.world.day + 6;
            order.issuerNpcId = foundTown->npcs.empty() ? std::string{}
                : foundTown->npcs.front().id;
            state.buyOrders[townId].push_back(order);
        }
    }

    // 4. Auction NPC bids and settlement.
    settleAuctions(state, items, data, messages);

    // 5. Exchange reserves slowly restore toward authored baselines.
    for (const auto& town : data.towns()) {
        const auto* tier = data.townTier(town.tierId);
        if (tier == nullptr || !tier->exchange.enabled) continue;
        auto& exchange = state.townExchange[town.id];
        if (exchange.goldReserve <= 0 && exchange.spiritStonesAvailable <= 0) {
            exchange.spiritStonesAvailable = tier->exchange.spiritStoneStock;
            exchange.goldReserve = tier->exchange.goldReserve;
            exchange.lastRestockDay = state.world.day;
        }
        const int stock = std::max(1, tier->exchange.spiritStoneStock);
        const int reserve = std::max(1, tier->exchange.goldReserve);
        if (exchange.spiritStonesAvailable < stock) ++exchange.spiritStonesAvailable;
        if (exchange.goldReserve < reserve) {
            const int step = std::max(50, reserve / 20);
            exchange.goldReserve = std::min(reserve, exchange.goldReserve + step);
        }
    }
    (void)balance;
    return messages;
}

bool MarketEngine::dispatchCaravan(core::GameState& state,
                                   const registry::GameDataRegistry& data,
                                   const registry::ItemRegistry& items,
                                   const ItemCatalog& catalog,
                                   const std::string& originTownId,
                                   const std::string& destinationTownId,
                                   std::string& message) {
    const auto* origin = townFor(data, originTownId);
    const auto* destination = townFor(data, destinationTownId);
    if (origin == nullptr || destination == nullptr || originTownId == destinationTownId) {
        message = "No caravan route connects those towns.";
        return false;
    }
    if (state.caravans.size() >= 8) {
        message = "The roads already carry as many caravans as they can handle.";
        return false;
    }
    const std::string itemId = pickCaravanCargo(data, items, catalog, state,
                                                originTownId, destinationTownId);
    if (itemId.empty()) {
        message = "No suitable caravan goods are available.";
        return false;
    }
    int travelHours = 8;
    const auto route = origin->travelHours.find(destinationTownId);
    if (route != origin->travelHours.end()) travelHours = std::max(4, route->second);
    core::CaravanState caravan;
    caravan.id = "caravan_" + std::to_string(state.nextMarketId++);
    caravan.originTownId = originTownId;
    caravan.destinationTownId = destinationTownId;
    caravan.departDay = state.world.day;
    caravan.arriveDay = state.world.day + std::max(1, (travelHours + 23) / 24);
    caravan.cargo.push_back({itemId, 2 + static_cast<int>(seedFromString(caravan.id) % 3u)});
    state.caravans.push_back(caravan);
    message = "Caravan " + caravan.id + " departs " + originTownId + " for " +
        destinationTownId + " carrying " + std::to_string(caravan.cargo.front().quantity) +
        " " + itemId + ".";
    return true;
}

bool MarketEngine::fulfilBuyOrder(core::GameState& state, const registry::ItemRegistry& items,
                                  const std::string& townId, const std::string& orderId,
                                  const std::string& itemId, int quantity,
                                  std::string& message) {
    auto townIt = state.buyOrders.find(townId);
    if (townIt == state.buyOrders.end()) {
        message = "There are no buy orders here.";
        return false;
    }
    auto orderIt = std::find_if(townIt->second.begin(), townIt->second.end(),
        [&orderId](const core::BuyOrderState& order) { return order.id == orderId; });
    if (orderIt == townIt->second.end() || orderIt->fulfilled || orderIt->expired) {
        message = "That buy order is no longer open.";
        return false;
    }
    if (orderIt->remaining <= 0) {
        message = "That buy order has already been filled.";
        return false;
    }
    const auto itemFound = items.items().find(itemId);
    if (itemFound == items.items().end()) {
        message = "That item cannot be sold.";
        return false;
    }
    if (!orderIt->itemId.empty() && orderIt->itemId != itemId) {
        message = "That order asks for " + orderIt->itemId + ".";
        return false;
    }
    if (orderIt->itemId.empty() && !orderIt->category.empty() &&
        itemFound->second.category != orderIt->category) {
        message = "That order asks for " + orderIt->category + " goods.";
        return false;
    }
    if (orderIt->currency != core::Currency::Gold) {
        message = "That order settles in another currency.";
        return false;
    }
    const int amount = std::min(std::max(1, quantity), orderIt->remaining);
    const auto* stack = state.character.inventory.stackFor(itemId);
    if (stack == nullptr || stack->quantity < amount) {
        message = "You do not have enough " + itemFound->second.name + " for that order.";
        return false;
    }
    const int paid = std::min(orderIt->unitPrice * amount,
                              std::max(0, static_cast<int>(std::floor(1.0e9))));
    if (!state.character.inventory.remove(itemId, amount, itemFound->second.weight)) {
        message = "The goods could not be handed over.";
        return false;
    }
    core::credit(state.character, {paid, core::Currency::Gold});
    orderIt->remaining -= amount;
    if (orderIt->remaining <= 0) orderIt->fulfilled = true;
    recordPlayerTrade(state, townId, itemFound->second, amount, false);
    message = "Filled " + std::string(orderIt->fulfilled ? "the " : "part of the ") +
        "order for " + itemFound->second.name + ": +" + std::to_string(paid) + " gold.";
    return true;
}

std::string MarketEngine::bestOrderHint(const core::GameState& state,
                                        const std::string& townId,
                                        const core::ItemDefinition& item) {
    const auto town = state.buyOrders.find(townId);
    if (town == state.buyOrders.end()) return {};
    int best = 0;
    for (const auto& order : town->second) {
        if (order.fulfilled || order.expired || order.remaining <= 0) continue;
        if (!order.itemId.empty() && order.itemId != item.id) continue;
        if (order.itemId.empty() && !order.category.empty() &&
            order.category != item.category) continue;
        best = std::max(best, order.unitPrice);
    }
    if (best <= 0) return {};
    return "Open buy order: " + std::to_string(best) + " gold each";
}

bool MarketEngine::createAuction(core::GameState& state, const registry::ItemRegistry& items,
                                 const std::string& townId, const std::string& itemId,
                                 int quantity, int minimumBid, int durationDays,
                                 std::string& message) {
    if (quantity <= 0 || minimumBid <= 0 || durationDays <= 0) {
        message = "Choose a positive quantity, minimum bid, and duration.";
        return false;
    }
    const auto itemFound = items.items().find(itemId);
    if (itemFound == items.items().end()) {
        message = "That item cannot be listed.";
        return false;
    }
    if (itemFound->second.unique || !itemFound->second.shopEligible) {
        message = "That item cannot be placed on the open auction.";
        return false;
    }
    const auto* stack = state.character.inventory.stackFor(itemId);
    if (stack == nullptr || stack->quantity < quantity) {
        message = "You do not have enough " + itemFound->second.name + " to list.";
        return false;
    }
    if (!state.character.inventory.remove(itemId, quantity, itemFound->second.weight)) {
        message = "The listed goods could not be escrowed.";
        return false;
    }
    core::AuctionListingState listing;
    listing.id = "auction_" + std::to_string(state.nextMarketId++);
    listing.townId = townId;
    listing.sellerId = "player";
    listing.itemId = itemId;
    listing.quantity = quantity;
    listing.minimumBid = minimumBid;
    listing.currentBid = 0;
    listing.closeDay = state.world.day + durationDays;
    state.auctionListings.push_back(listing);
    message = "Listed " + std::to_string(quantity) + " " + itemFound->second.name +
        " at auction (minimum " + std::to_string(minimumBid) + " gold, closes day " +
        std::to_string(listing.closeDay) + ").";
    return true;
}

bool MarketEngine::placeAuctionBid(core::GameState& state, const registry::ItemRegistry& items,
                                   const std::string& listingId, int bid,
                                   const std::string& bidderId, std::string& message) {
    auto listing = std::find_if(state.auctionListings.begin(), state.auctionListings.end(),
        [&listingId](const core::AuctionListingState& entry) { return entry.id == listingId; });
    if (listing == state.auctionListings.end() || listing->settled || listing->sold) {
        message = "That auction is not open.";
        return false;
    }
    if (state.world.day > listing->closeDay) {
        message = "That auction has closed.";
        return false;
    }
    const int nextBid = std::max(bid, std::max(listing->minimumBid, listing->currentBid + 1));
    if (nextBid <= listing->currentBid || nextBid < listing->minimumBid) {
        message = "Your bid must beat the current bid and meet the minimum.";
        return false;
    }
    const bool sameBidder = listing->currentBidderId == bidderId;
    const int debitAmount = sameBidder ? nextBid - listing->currentBid : nextBid;
    if (!debitBidder(state, bidderId, debitAmount)) {
        message = "You cannot cover that bid.";
        return false;
    }
    if (!sameBidder && !listing->currentBidderId.empty())
        creditBidder(state, listing->currentBidderId, listing->currentBid);
    listing->currentBid = nextBid;
    listing->currentBidderId = bidderId;
    const auto itemFound = items.items().find(listing->itemId);
    message = "Bid " + std::to_string(nextBid) + " gold on " +
        (itemFound == items.items().end() ? listing->itemId : itemFound->second.name) + ".";
    return true;
}

void MarketEngine::settleAuctions(core::GameState& state, const registry::ItemRegistry& items,
                                  const registry::GameDataRegistry& data,
                                  std::vector<std::string>& messages) {
    for (auto& listing : state.auctionListings) {
        if (listing.settled || state.world.day < listing.closeDay) continue;
        // Before closing, allow one deterministic NPC bid on open listings.
        if (state.world.day == listing.closeDay && listing.currentBid >= listing.minimumBid) {
            // Already has a bid; let it settle below.
        } else if (!listing.currentBidderId.empty() || listing.currentBid == 0) {
            const auto* town = townFor(data, listing.townId);
            const core::Npc* candidate = nullptr;
            if (town != nullptr) {
                for (const auto& npc : state.world.npcs) {
                    if (!npc.alive || npc.settlementId != listing.townId) continue;
                    if (npc.character.goldCoins <= listing.minimumBid) continue;
                    candidate = &npc;
                    break;
                }
            }
            if (candidate != nullptr && candidate->character.goldCoins >= listing.minimumBid) {
                const std::uint64_t roll = seedFromString(
                    listing.id + "|" + std::to_string(state.world.day));
                if (roll % 100u < 70u) {
                    const int bid = std::max(listing.minimumBid, listing.currentBid + 1);
                    if (debitBidder(state, candidate->persistentId, bid)) {
                        if (!listing.currentBidderId.empty())
                            creditBidder(state, listing.currentBidderId, listing.currentBid);
                        listing.currentBid = bid;
                        listing.currentBidderId = candidate->persistentId;
                    }
                }
            }
        }
        const auto itemFound = items.items().find(listing.itemId);
        if (itemFound == items.items().end()) {
            listing.settled = true;
            continue;
        }
        if (!listing.currentBidderId.empty() && listing.currentBid > 0) {
            listing.sold = true;
            if (listing.currentBidderId == "player") {
                if (!addItem(state, items, listing.itemId, listing.quantity)) {
                    // Refund the winning bid if delivery fails.
                    core::credit(state.character, {listing.currentBid, core::Currency::Gold});
                    listing.sold = false;
                    listing.currentBidderId.clear();
                }
            } else if (auto* winner = findNpc(state, listing.currentBidderId)) {
                winner->character.inventory.add(itemFound->second, listing.quantity);
            }
            if (listing.sold && listing.sellerId == "player") {
                const int proceeds = std::max(0, static_cast<int>(listing.currentBid * 0.9));
                core::credit(state.character, {proceeds, core::Currency::Gold});
                messages.push_back("Auction " + listing.id + " sold for " +
                    std::to_string(listing.currentBid) + " gold (after house fee: " +
                    std::to_string(proceeds) + ").");
            }
            if (listing.sold && listing.sellerId != "player") {
                if (auto* seller = findNpc(state, listing.sellerId))
                    core::credit(seller->character, {listing.currentBid, core::Currency::Gold});
            }
        } else {
            // No sale: return escrowed goods to the seller.
            if (listing.sellerId == "player")
                addItem(state, items, listing.itemId, listing.quantity);
            else if (auto* seller = findNpc(state, listing.sellerId))
                seller->character.inventory.add(itemFound->second, listing.quantity);
            messages.push_back("Auction " + listing.id + " ended without a bid.");
        }
        listing.settled = true;
    }
    // Keep settled records for the UI for a short window, then prune.
    state.auctionListings.erase(std::remove_if(state.auctionListings.begin(),
        state.auctionListings.end(),
        [&state](const core::AuctionListingState& listing) {
            return listing.settled && state.world.day > listing.closeDay + 3;
        }), state.auctionListings.end());
}

double MarketEngine::exchangeBuyMultiplier(const core::GameState& state,
                                           const std::string& townId,
                                           const registry::TownTierDefinition& tier) {
    const int base = std::max(1, tier.exchange.spiritStoneStock);
    const auto found = state.townExchange.find(townId);
    const int available = found == state.townExchange.end()
        ? base : std::max(0, found->second.spiritStonesAvailable);
    if (available >= base) return 1.0;
    const double ratio = static_cast<double>(available) / static_cast<double>(base);
    return 1.0 + (1.0 - ratio) * 0.25;
}

double MarketEngine::exchangeSellMultiplier(const core::GameState& state,
                                            const std::string& townId,
                                            const registry::TownTierDefinition& tier) {
    const int base = std::max(1, tier.exchange.goldReserve);
    const auto found = state.townExchange.find(townId);
    const int reserve = found == state.townExchange.end()
        ? base : std::max(0, found->second.goldReserve);
    if (reserve >= base) return 1.0;
    const double ratio = static_cast<double>(reserve) / static_cast<double>(base);
    return 0.80 + 0.20 * ratio;
}

} // namespace terra::systems
