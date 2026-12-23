#pragma once

#include "core/Inventory.h"

#include <string>
#include <unordered_map>

namespace terra::ui {

// Shared item filtering for inventory, shops, loot, storage and Master Mode.
// UI-only state; selections are matched by name (not list index) so they stay
// valid as the catalog grows.
struct ItemRowKey {
    std::string itemId;
    std::string instanceId;
    bool operator==(const ItemRowKey&) const = default;
};

inline ItemRowKey itemRowKey(const std::string& itemId,
                             const std::string& instanceId = {}) {
    return {itemId, instanceId};
}

// Stable identifier for ImGui IDs/command targets: instanced rows use their
// globally unique instance id, ordinary stacks use item id.
inline std::string itemRowIdentifier(const ItemRowKey& key) {
    return key.instanceId.empty() ? key.itemId : key.instanceId;
}

struct ItemFilterState {
    char search[64]{};
    std::string category{"All"};
    int tierMin{0};
    int tierMax{4};
    std::string rarity{"All"};
    std::string powerBand{"All"};
    std::string element{"All"};
    int source{0}; // 0 all, 1 authored, 2 generated
    int sort{0};   // 0 name, 1 category, 2 tier, 3 value, 4 weight, 5 quantity
};

// `powerBand` is the realm-relative band (bad/common/rare/legendary) from the
// runtime classifier; pass it when state.powerBand is narrowing the list.
bool itemMatchesFilter(const ItemFilterState& state, const core::ItemDefinition& definition,
                       const std::string& powerBand = {});

// Draws search + category/rarity/element/source combos, tier range and sort.
void drawItemFilterBar(ItemFilterState& state,
                       const std::unordered_map<std::string, core::ItemDefinition>& catalog,
                       const char* idSuffix = "");

} // namespace terra::ui
