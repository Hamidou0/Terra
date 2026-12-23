#pragma once

#include "core/Inventory.h"

#include <string>
#include <unordered_map>

namespace terra::core {
struct GameState;
struct ItemDefinition;
}
namespace terra::app {
class GameSession;
}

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
    // 0 name, 1 category, 2 tier, 3 value, 4 weight, 5 quantity,
    // 6 normalized value, 7 power band.
    int sort{0};
    bool ascending{true};
};

// `powerBand` is the realm-relative band (bad/common/rare/legendary) from the
// runtime classifier; pass it when state.powerBand is narrowing the list.
bool itemMatchesFilter(const ItemFilterState& state, const core::ItemDefinition& definition,
                       const std::string& powerBand = {});

// Draws search + category/rarity/element/source combos, tier range and sort.
void drawItemFilterBar(ItemFilterState& state,
                       const std::unordered_map<std::string, core::ItemDefinition>& catalog,
                       const char* idSuffix = "");

// Persisted per-screen filters. Defaults (empty search / All / sort 0 /
// ascending) are omitted from the save. Search is bounded to 63 chars.
void saveItemFilter(core::GameState& state, const std::string& screenId,
                    const ItemFilterState& filter);
bool loadItemFilter(const core::GameState& state, const std::string& screenId,
                    ItemFilterState& filter);

// Shared normalized valuation for sorting/display (crafted-aware).
double itemFilterNormalizedValue(const app::GameSession& session,
                                 const core::ItemDefinition& item,
                                 const std::string& instanceId = {});
// Shared comparison tooltip against the matching equipped piece.
void drawItemComparison(const app::GameSession& session,
                        const core::ItemDefinition& item,
                        const std::string& instanceId = {});
// Power-band legend popover (bands are relative to class + realm tier;
// economic rarity is separate).
void drawPowerBandLegendButton(const char* idSuffix = "");
std::string powerBandLegendText();

} // namespace terra::ui
