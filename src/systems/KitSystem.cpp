#include "KitSystem.h"

#include <set>

namespace terra::systems {

std::vector<std::string> KitSystem::resolve(const registry::KitDefinition& kit,
                                            const ItemCatalog& catalog,
                                            const std::string& seedKey) {
    std::vector<std::string> result;
    std::set<std::string> seen;
    for (const auto& itemId : kit.fixedItemIds) {
        if (itemId.empty() || !seen.insert(itemId).second) continue;
        result.push_back(itemId);
    }
    if (kit.poolCount <= 0 || kit.itemBudgetId.empty()) return result;
    const auto* budget = catalog.data().itemBudget(kit.itemBudgetId);
    if (budget == nullptr) return result;
    ItemPoolFilter filter = ItemCatalog::filterFromBudget(
        *budget, catalog.defaultGoldPerSpiritStone());
    filter.requireShopEligible = kit.requireShopEligible;
    filter.excludeUnique = true;
    filter.excludedIds.assign(seen.begin(), seen.end());
    filter.guaranteedIds.clear();
    const std::uint64_t seed = ItemCatalog::stableHash(
        "kit|" + kit.id + "|" + seedKey);
    for (const auto& itemId : catalog.select(filter, kit.poolCount, seed))
        if (!itemId.empty() && seen.insert(itemId).second)
            result.push_back(itemId);
    return result;
}

std::vector<std::string> KitSystem::resolveById(const registry::GameDataRegistry& data,
                                                const ItemCatalog& catalog,
                                                const std::string& kitId,
                                                const std::string& seedKey) {
    const auto* kit = data.itemKit(kitId);
    if (kit == nullptr) return {};
    return resolve(*kit, catalog, seedKey);
}

std::vector<std::string> KitSystem::mergeUnique(
        const std::vector<std::string>& explicitIds,
        const std::vector<std::string>& kitIds) {
    std::vector<std::string> result;
    std::set<std::string> seen;
    for (const auto& itemId : explicitIds)
        if (!itemId.empty() && seen.insert(itemId).second) result.push_back(itemId);
    for (const auto& itemId : kitIds)
        if (!itemId.empty() && seen.insert(itemId).second) result.push_back(itemId);
    return result;
}

} // namespace terra::systems
