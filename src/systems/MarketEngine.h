#pragma once

#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/ItemCatalog.h"

#include <string>
#include <vector>

namespace terra::systems {

// Deterministic living-economy layer. It never invents prices from live
// catalog averages: authored base quotes are only multiplied by a bounded,
// decaying pressure factor. All state is persisted in GameState (v53).
class MarketEngine {
public:
    // 1.0 for an untouched market; bounded 0.65..1.75 after activity.
    static double priceMultiplier(const core::GameState& state,
                                  const std::string& townId,
                                  const core::ItemDefinition& item);
    static std::string priceReason(const core::GameState& state,
                                   const std::string& townId,
                                   const core::ItemDefinition& item);
    static void recordPlayerTrade(core::GameState& state, const std::string& townId,
                                  const core::ItemDefinition& item, int quantity,
                                  bool playerBought);

    // Daily pass: decay pressure, publish capped history, advance caravans,
    // rotate buy orders, auction settlements/bids, and exchange reserves.
    static std::vector<std::string> advanceDay(
        core::GameState& state, const registry::GameDataRegistry& data,
        const registry::ItemRegistry& items, const ItemCatalog& catalog,
        const config::BalanceConfig& balance);

    // Caravans.
    static bool dispatchCaravan(core::GameState& state,
                                const registry::GameDataRegistry& data,
                                const registry::ItemRegistry& items,
                                const ItemCatalog& catalog,
                                const std::string& originTownId,
                                const std::string& destinationTownId,
                                std::string& message);

    // Town/organization buy orders. Fulfilment removes non-instanced items
    // from the player's pack and pays the order price atomically.
    static bool fulfilBuyOrder(core::GameState& state, const registry::ItemRegistry& items,
                               const std::string& townId, const std::string& orderId,
                               const std::string& itemId, int quantity,
                               std::string& message);
    static std::string bestOrderHint(const core::GameState& state, const std::string& townId,
                                     const core::ItemDefinition& item);

    // Auctions. Player listings escrow the item; bids are atomic and escrow
    // currency. NPCs bid during the daily settlement pass.
    static bool createAuction(core::GameState& state, const registry::ItemRegistry& items,
                              const std::string& townId, const std::string& itemId,
                              int quantity, int minimumBid, int durationDays,
                              std::string& message);
    static bool placeAuctionBid(core::GameState& state, const registry::ItemRegistry& items,
                                const std::string& listingId, int bid,
                                const std::string& bidderId, std::string& message);
    static void settleAuctions(core::GameState& state, const registry::ItemRegistry& items,
                               const registry::GameDataRegistry& data,
                               std::vector<std::string>& messages);

    // Dynamic exchange pressure, 1.0 at full authored reserves.
    static double exchangeBuyMultiplier(const core::GameState& state,
                                        const std::string& townId,
                                        const registry::TownTierDefinition& tier);
    static double exchangeSellMultiplier(const core::GameState& state,
                                         const std::string& townId,
                                         const registry::TownTierDefinition& tier);
};

} // namespace terra::systems
