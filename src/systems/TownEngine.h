#pragma once

#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/ItemCatalog.h"

#include <string>
#include <vector>

namespace terra::systems {

class TownEngine {
public:
    TownEngine(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
               const config::BalanceConfig& balance);

    const registry::TownDefinition* town(const std::string& townId) const;
    void ensureStock(core::GameState& state) const;
    bool restockIfDue(core::GameState& state) const;
    // Explicit featured stock union persisted dynamic assortment snapshot and
    // any existing stock keys for this building. Use this in UI, pulse,
    // society, and production instead of reading building.stockItemIds.
    static std::vector<std::string> stockedItemIds(
        const core::GameState& state, const std::string& townId,
        const registry::TownBuildingDefinition& building);
    int currentHour(const core::GameState& state) const;
    double reputationDiscount(const core::Character& character) const;
    int buyPrice(const core::Character& character, const core::ItemDefinition& item) const;
    int sellPrice(const core::Character& character, const core::ItemDefinition& item) const;
    int buyPrice(const core::Character& character, const core::ItemDefinition& item,
                 int remainingStock, int baseStock) const;
    // Town-event demand adjustment for an item category in one town.
    double eventDemandMultiplier(const core::GameState& state, const std::string& townId,
                                 const core::ItemDefinition& item) const;
    // Permanent regional demand for an item category in one town.
    double specialtyMultiplier(const std::string& townId,
                               const core::ItemDefinition& item) const;
    core::Price sellPriceQuote(const core::GameState& state, const std::string& townId,
                               const core::Character& character,
                               const core::ItemDefinition& item,
                               const registry::TownBuildingDefinition& building) const;
    int buyPrice(const core::GameState& state, const std::string& townId,
                 const core::Character& character, const core::ItemDefinition& item,
                 int remainingStock, int baseStock) const;
    int sellPrice(const core::Character& character, const core::ItemDefinition& item,
                  int remainingStock, int baseStock) const;
    core::Price buyPriceQuote(const core::Character& character,
                              const core::ItemDefinition& item, int remainingStock,
                              int baseStock) const;
    core::Price buyPriceQuote(const core::GameState& state, const std::string& townId,
                              const core::Character& character,
                              const core::ItemDefinition& item, int remainingStock,
                              int baseStock) const;
    core::Price sellPriceQuote(const core::Character& character,
                               const core::ItemDefinition& item) const;
    core::Price sellPriceQuote(const core::Character& character,
                               const core::ItemDefinition& item,
                               const registry::TownBuildingDefinition& building) const;
    // Categories a merchant buys ({"*"} = everything), derived from data or
    // service type, and the price modifier they pay relative to fair value.
    std::vector<std::string> buyCategoriesFor(
        const registry::TownBuildingDefinition& building) const;
    double buildingSellModifier(const registry::TownBuildingDefinition& building) const;
    bool buysCategory(const registry::TownBuildingDefinition& building,
                      const core::ItemDefinition& item, std::string* reason = nullptr) const;
    bool serviceAvailable(const core::GameState& state, const registry::TownDefinition& town,
                          const std::string& buildingId, std::string& reason) const;
    const registry::TownBuildingDefinition* townBuilding(const registry::TownDefinition& town,
                                                          const std::string& buildingId) const;
    const registry::TownNpcDefinition* townNpc(const registry::TownDefinition& town,
                                               const std::string& npcId) const;
    std::vector<std::string> activityIdsForBuilding(const registry::TownDefinition& town,
                                                    const std::string& buildingId) const;
    std::vector<std::string> activityIdsForNpc(const registry::TownDefinition& town,
                                               const std::string& npcId) const;
    bool npcWorking(const core::GameState& state, const core::Npc& npc) const;
    bool buy(core::GameState& state, const std::string& townId, const std::string& buildingId,
             const std::string& itemId, std::string& message) const;
    // Multi-unit variants: price recomputed per unit as stock depletes and
    // the whole lot is atomic (no partial buys).
    bool buy(core::GameState& state, const std::string& townId, const std::string& buildingId,
             const std::string& itemId, int quantity, std::string& message) const;
    // Total price of `quantity` units of an item currently in stock (scarcity
    // pricing applied per unit as shelves empty). -1 when unavailable.
    int buyBulkQuote(const core::GameState& state, const std::string& townId,
                     const core::Character& character, const core::ItemDefinition& item,
                     const std::string& buildingId, int quantity) const;
    // Largest count up to `wanted` the character can both find in stock and
    // pay for (0 when stock is empty or nothing is affordable). The chosen
    // count's total price is written to `totalPrice` (-1 when zero).
    int buyAffordableQuantity(const core::GameState& state, const std::string& townId,
                              const core::Character& character,
                              const core::ItemDefinition& item, const std::string& buildingId,
                              int wanted, int& totalPrice) const;
    bool sell(core::Character& character, const std::string& itemId, int quantity,
              std::string& message) const;
    bool sell(core::GameState& state, const std::string& townId, const std::string& buildingId,
              const std::string& itemId, int quantity, std::string& message) const;
    bool buyMeal(core::GameState& state, const std::string& townId,
                 const std::string& buildingId, std::string& message) const;
    bool buyLodging(core::GameState& state, const std::string& townId,
                    const std::string& buildingId, int hours, std::string& message) const;
    void ensureExchange(core::GameState& state) const;
    core::Price exchangeBuyPrice(const core::GameState& state, const std::string& townId) const;
    core::Price exchangeSellPrice(const core::GameState& state, const std::string& townId) const;
    bool buySpiritStones(core::GameState& state, const std::string& townId, int stones,
                         std::string& message) const;
    bool sellSpiritStones(core::GameState& state, const std::string& townId, int stones,
                          std::string& message) const;
    bool convertDenomination(core::GameState& state, const std::string& townId,
                             const std::string& fromItemId, const std::string& toItemId,
                             int count, std::string& message) const;
    static int denominationStones(const std::string& itemId);

private:
    const core::ItemDefinition* item(const std::string& itemId) const;
    std::vector<std::string> generateAssortment(
        const registry::TownDefinition& town,
        const registry::TownBuildingDefinition& building,
        long long restockEpoch) const;
    long long currentRestockEpoch(const core::GameState& state) const;

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
    systems::ItemCatalog catalog_;
};

} // namespace terra::systems
