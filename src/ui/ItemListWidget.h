#pragma once

#include "app/GameSession.h"
#include "core/Inventory.h"
#include "ItemFilter.h"

#include <string>

namespace terra::ui {

class Assets;

struct ItemListRowView {
    std::string itemId;
    std::string instanceId;
    std::string key;       // stable row identity for ImGui and selection
    std::string displayName;
    std::string rarity{"common"};
    std::string category;
    std::string description;
    int quantity{1};
    int durability{0};
    int maximumDurability{0};
    int value{0};
    double weight{0.0};
    bool unidentified{false};
};

// Shared catalog-facing label/rarity resolution for inventory, shop, storage
// and loot-style lists. Crafted names override template names.
std::string itemListDisplayName(const app::GameSession& session,
                                const core::ItemDefinition& item,
                                const std::string& itemId,
                                const std::string& instanceId = {});
std::string itemListRarity(const app::GameSession& session,
                           const core::ItemDefinition& item,
                           const std::string& instanceId = {});

// Shared icon + rarity-colored selectable label used by inventory and shop
// tables. Caller sets up the ImGui table row/column and owns any extra columns
// or inspector tooltip; returns true when the row was clicked.
bool drawItemListIdentityCell(const ItemListRowView& row, const Assets* assets,
                              bool selected, bool useSelectable = true);

} // namespace terra::ui
