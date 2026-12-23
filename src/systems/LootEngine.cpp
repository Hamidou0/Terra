#include "LootEngine.h"

#include "registry/GameDataRegistry.h"
#include "systems/ItemCatalog.h"

#include <algorithm>

namespace terra::systems {
namespace {

std::uint64_t hashString(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char ch : text) {
        hash ^= ch;
        hash *= 1099511628211ull;
    }
    return hash;
}

} // namespace

std::uint64_t LootEngine::seedFor(const std::string& key, long long day, unsigned salt) {
    return hashString(key) ^ (static_cast<std::uint64_t>(day + 1) * 0x9E3779B97F4A7C15ull) ^
           (static_cast<std::uint64_t>(salt + 1) * 0xC2B2AE3D27D4EB4Full);
}

core::PendingLoot LootEngine::rollLoot(
    const registry::LootTableDefinition& table,
    const std::unordered_map<std::string, core::ItemDefinition>& catalog,
    const std::string& sourceName, const std::string& sourceKind,
    const std::string& townId, long long day, unsigned salt,
    const ItemCatalog* itemCatalog, const registry::GameDataRegistry* data,
    const std::string& containerProfileId, int lockLevel, int qualityBonus) {
    core::PendingLoot pile;
    pile.active = true;
    pile.sourceName = sourceName;
    pile.sourceKind = sourceKind;
    pile.townId = townId;
    pile.expiresDay = day + 2;
    std::mt19937_64 rng(seedFor(table.id + "|" + sourceKind, day, salt));
    int entryIndex = 0;
    const auto nextEntryId = [&entryIndex] {
        return "loot" + std::to_string(entryIndex++);
    };

    const registry::ItemBudgetDefinition* budget = nullptr;
    if (data != nullptr) {
        const std::string profileId = !containerProfileId.empty()
            ? containerProfileId : table.containerProfileId;
        if (const auto* profile = data->containerProfile(profileId);
            profile != nullptr && !profile->itemBudgetId.empty())
            budget = data->itemBudget(profile->itemBudgetId);
        if (budget == nullptr && !table.itemBudgetId.empty())
            budget = data->itemBudget(table.itemBudgetId);
    }

    for (const auto& roll : table.rolls) {
        if (std::uniform_real_distribution<double>(0.0, 1.0)(rng) >= roll.chance) continue;
        if (!roll.currency.empty()) {
            const int amount = roll.currencyMin >= roll.currencyMax
                ? roll.currencyMin
                : std::uniform_int_distribution<int>(roll.currencyMin, roll.currencyMax)(rng);
            if (amount <= 0) continue;
            core::LootEntry entry;
            entry.entryId = nextEntryId();
            entry.quantity = amount;
            entry.currency = core::currencyFromId(roll.currency);
            entry.isCurrency = true;
            pile.entries.push_back(std::move(entry));
            continue;
        }
        std::string itemId = roll.itemId;
        if (itemId.empty()) {
            if (itemCatalog != nullptr) {
                ItemPoolFilter filter;
                if (budget != nullptr) {
                    filter = ItemCatalog::filterFromBudget(
                        *budget, itemCatalog->defaultGoldPerSpiritStone());
                } else {
                    filter.tierMin = roll.tier >= 0 ? roll.tier : 0;
                    filter.tierMax = roll.tier >= 0 ? roll.tier : 0;
                }
                if (!roll.category.empty()) filter.categories = {roll.category};
                if (roll.tier >= 0) {
                    filter.tierMin = roll.tier;
                    filter.tierMax = roll.tier;
                    filter.commonBandTierCap = 12;
                    filter.rareBandTierCap = 12;
                    filter.materialTierCap = 12;
                }
                filter.requireShopEligible = true;
                filter.excludeUnique = true;
                filter.guaranteedIds.clear();
                const auto picks = itemCatalog->select(filter, 1, rng());
                if (picks.empty()) continue;
                itemId = picks.front();
            } else {
                std::vector<std::string> candidates;
                for (const auto& [id, def] : catalog) {
                    if (def.unique) continue;
                    if (def.category != roll.category) continue;
                    if (roll.tier >= 0 && def.tier != roll.tier) continue;
                    candidates.push_back(id);
                }
                if (candidates.empty()) continue;
                std::sort(candidates.begin(), candidates.end());
                itemId = candidates[std::uniform_int_distribution<std::size_t>(
                    0, candidates.size() - 1)(rng)];
            }
        }
        const auto found = catalog.find(itemId);
        if (found == catalog.end()) continue;
        const int quantity = roll.minQty >= roll.maxQty
            ? roll.minQty
            : std::uniform_int_distribution<int>(roll.minQty, roll.maxQty)(rng);
        const bool instanced = found->second.category == "weapon" ||
            found->second.category == "armor" || found->second.stackLimit <= 1;
        if (instanced) {
            for (int i = 0; i < quantity; ++i) {
                core::LootEntry entry;
                entry.entryId = nextEntryId();
                entry.itemId = itemId;
                entry.quantity = 1;
                const double durabilityRoll = std::uniform_real_distribution<double>(0.6, 1.0)(rng);
                entry.durability = std::max(1, static_cast<int>(
                    found->second.maximumDurability * durabilityRoll));
                pile.entries.push_back(std::move(entry));
            }
        } else {
            core::LootEntry entry;
            entry.entryId = nextEntryId();
            entry.itemId = itemId;
            entry.quantity = quantity;
            pile.entries.push_back(std::move(entry));
        }
    }
    if (pile.entries.empty()) pile.active = false;
    // Visible lock difficulty / container quality adds one bounded bonus pick
    // through the same shared catalog and budget (never a free high-tier item).
    if (lockLevel > 0 && itemCatalog != nullptr && data != nullptr && budget != nullptr) {
        ItemPoolFilter filter = ItemCatalog::filterFromBudget(
            *budget, itemCatalog->defaultGoldPerSpiritStone());
        filter.requireShopEligible = true;
        filter.excludeUnique = true;
        filter.guaranteedIds.clear();
        if (qualityBonus >= 2 && filter.minBand.empty()) filter.minBand = "common";
        const auto picks = itemCatalog->select(filter, 1, rng());
        if (!picks.empty()) {
            core::LootEntry entry;
            entry.entryId = nextEntryId();
            entry.itemId = picks.front();
            entry.quantity = 1;
            pile.entries.push_back(std::move(entry));
        }
    }
    return pile;
}

} // namespace terra::systems
