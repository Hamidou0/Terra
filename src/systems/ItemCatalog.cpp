#include "ItemCatalog.h"
#include "IngredientPool.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <sstream>

namespace terra::systems {
namespace {

int bandRankOrCommon(const std::string& band) {
    const int rank = powerBandRank(band);
    return rank < 0 ? 1 : rank;
}

bool containsId(const std::vector<std::string>& ids, const std::string& id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

} // namespace

ItemCatalog::ItemCatalog(const registry::GameDataRegistry& data,
                         const registry::ItemRegistry& items,
                         const config::BalanceConfig* balance)
    : data_(data), items_(items), balance_(balance), classifier_(data, items) {}

const PowerInfo* ItemCatalog::itemInfo(const std::string& itemId) const {
    return classifier_.itemInfo(itemId);
}

const PowerInfo* ItemCatalog::techniqueInfo(const std::string& techniqueId) const {
    return classifier_.techniqueInfo(techniqueId);
}

PowerInfo ItemCatalog::evaluateItem(const core::ItemDefinition& item) const {
    return classifier_.evaluateItem(item);
}

double ItemCatalog::defaultGoldPerSpiritStone() const {
    return balance_ != nullptr && balance_->exchange.goldPerSpiritStone > 0
        ? static_cast<double>(balance_->exchange.goldPerSpiritStone)
        : 10000.0;
}

double ItemCatalog::normalizedValue(const core::ItemDefinition& item,
                                    double goldPerSpiritStone) const {
    double rate = goldPerSpiritStone;
    if (!(rate > 0.0) && balance_ != nullptr)
        rate = static_cast<double>(balance_->exchange.goldPerSpiritStone);
    if (!(rate > 0.0)) rate = 1.0;
    const double pricePower = data_.crafting().pricePower(item.tier);
    const double tierFactor = std::isfinite(pricePower) && pricePower > 0.0 ? pricePower : 1.0;
    const double currencyFactor = item.currency == core::Currency::SpiritStones ? rate : 1.0;
    return std::max(0.0, static_cast<double>(item.value)) * tierFactor * currencyFactor;
}

bool ItemCatalog::matches(const core::ItemDefinition& item, const ItemPoolFilter& filter,
                          const PowerInfo& info, double goldPerSpiritStone) const {
    if (item.tier < filter.tierMin || item.tier > filter.tierMax) return false;
    if (filter.requireShopEligible && !item.shopEligible) return false;
    if (filter.excludeUnique && item.unique) return false;
    if (!filter.allowGenerated && item.generated) return false;
    if (containsId(filter.excludedIds, item.id)) return false;

    if (!filter.categories.empty() &&
        !containsId(filter.categories, item.category))
        return false;
    if (!filter.currencies.empty() &&
        std::find(filter.currencies.begin(), filter.currencies.end(), item.currency) ==
            filter.currencies.end())
        return false;
    if (!filter.combatStyles.empty() &&
        !containsId(filter.combatStyles, item.combatStyleId))
        return false;
    if (!filter.requiredTags.empty() || !filter.excludedTags.empty()) {
        const auto tags = IngredientPool::tagsForItem(item);
        for (const auto& tag : filter.requiredTags)
            if (std::find(tags.begin(), tags.end(), tag) == tags.end()) return false;
        for (const auto& tag : filter.excludedTags)
            if (std::find(tags.begin(), tags.end(), tag) != tags.end()) return false;
    }
    if (!filter.powerClasses.empty()) {
        bool classMatch = false;
        for (const auto& wanted : filter.powerClasses) {
            if (info.powerClass == wanted || info.powerFamily == wanted ||
                info.powerClass.starts_with(wanted + ":")) {
                classMatch = true;
                break;
            }
        }
        if (!classMatch) return false;
    }

    const int band = bandRankOrCommon(info.powerBand);
    if (!filter.minBand.empty() && band < powerBandRank(filter.minBand)) return false;
    if (!filter.maxBand.empty() && powerBandRank(filter.maxBand) >= 0 &&
        band > powerBandRank(filter.maxBand))
        return false;
    const int bandCap = band <= 1 ? filter.commonBandTierCap : filter.rareBandTierCap;
    if (item.tier > bandCap) return false;
    if ((item.category == "material" || item.category == "ingredient" ||
         item.category == "rune") && item.tier > filter.materialTierCap)
        return false;

    const bool allowSpiritStones = filter.currencies.empty() ||
        std::find(filter.currencies.begin(), filter.currencies.end(),
                  core::Currency::SpiritStones) != filter.currencies.end();
    if (item.currency == core::Currency::SpiritStones && !allowSpiritStones) {
        // Even when currencies were left unrestricted, the default mortal
        // fallback still respects the value cap below (spirit goods normalize
        // through the exchange rate).
    }

    if (filter.maxNormalizedValue > 0.0 &&
        normalizedValue(item, goldPerSpiritStone) > filter.maxNormalizedValue)
        return false;

    if (!filter.bandWeights.empty()) {
        const auto found = filter.bandWeights.find(info.powerBand);
        if (found == filter.bandWeights.end() || !(found->second > 0.0)) return false;
    }
    return true;
}

std::vector<const core::ItemDefinition*> ItemCatalog::candidates(
        const ItemPoolFilter& filter) const {
    std::vector<const core::ItemDefinition*> result;
    for (const auto& [id, item] : items_.items()) {
        (void)id;
        const auto* info = classifier_.itemInfo(item.id);
        if (info == nullptr) continue;
        if (matches(item, filter, *info, filter.goldPerSpiritStone))
            result.push_back(&item);
    }
    std::sort(result.begin(), result.end(),
        [](const core::ItemDefinition* a, const core::ItemDefinition* b) {
            return a->id < b->id;
        });
    return result;
}

std::vector<std::string> ItemCatalog::select(const ItemPoolFilter& filter, int count,
                                             std::uint64_t seed) const {
    std::vector<std::string> chosen;
    std::set<std::string> chosenSet;
    for (const auto& id : filter.guaranteedIds) {
        if (!items_.items().contains(id) || chosenSet.contains(id)) continue;
        chosen.push_back(id);
        chosenSet.insert(id);
        if (count > 0 && static_cast<int>(chosen.size()) >= count) return chosen;
    }
    if (count <= 0) return chosen;

    struct Candidate {
        std::string id;
        double weight{1.0};
    };
    std::vector<Candidate> pool;
    for (const auto* item : candidates(filter)) {
        if (chosenSet.contains(item->id)) continue;
        const auto* info = classifier_.itemInfo(item->id);
        if (info == nullptr) continue;
        double weight = 1.0;
        if (!filter.bandWeights.empty()) {
            const auto found = filter.bandWeights.find(info->powerBand);
            if (found == filter.bandWeights.end() || !(found->second > 0.0)) continue;
            weight = found->second;
        }
        if (std::isfinite(weight) && weight > 0.0)
            pool.push_back({item->id, weight});
    }
    if (pool.empty()) return chosen;

    std::mt19937_64 rng(seed);
    while (static_cast<int>(chosen.size()) < count && !pool.empty()) {
        double total = 0.0;
        for (const auto& candidate : pool) total += candidate.weight;
        if (!(total > 0.0)) break;
        std::uniform_real_distribution<double> dist(0.0, total);
        double roll = dist(rng);
        std::size_t pick = pool.size() - 1;
        for (std::size_t i = 0; i < pool.size(); ++i) {
            roll -= pool[i].weight;
            if (roll <= 0.0) { pick = i; break; }
        }
        chosen.push_back(pool[pick].id);
        chosenSet.insert(pool[pick].id);
        pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(pick));
    }
    return chosen;
}

std::string ItemCatalog::coverageReport() const {
    std::vector<ItemPoolFilter> pools;
    const double goldRate = defaultGoldPerSpiritStone();
    for (const auto& profile : data_.shopProfiles()) {
        ItemPoolFilter filter;
        filter.categories = profile.includeCategories;
        for (const auto& excluded : profile.excludeCategories) {
            filter.categories.erase(std::remove(filter.categories.begin(),
                filter.categories.end(), excluded), filter.categories.end());
        }
        filter.bandWeights = profile.bandWeights;
        filter.minBand = profile.minBand;
        filter.maxBand = profile.maxBand;
        filter.maxNormalizedValue = profile.maxNormalizedValue;
        filter.requireShopEligible = profile.requireShopEligible;
        filter.allowGenerated = profile.includeGenerated;
        filter.goldPerSpiritStone = goldRate;
        pools.push_back(std::move(filter));
    }
    for (const auto& budget : data_.itemBudgets())
        pools.push_back(filterFromBudget(budget, goldRate));

    // Explicit authored references (featured shop goods, pinned loot rolls,
    // recipes/cooking/quests/backgrounds/animal products) count as reachable
    // authored overrides, not orphans.
    std::set<std::string> authored;
    for (const auto& town : data_.towns()) {
        for (const auto& building : town.buildings)
            for (const auto& id : building.stockItemIds) authored.insert(id);
    }
    for (const auto& table : data_.lootTables()) {
        for (const auto& roll : table.rolls)
            if (!roll.itemId.empty()) authored.insert(roll.itemId);
    }
    for (const auto& background : data_.backgrounds())
        for (const auto& id : background.startingItemIds) authored.insert(id);
    for (const auto& recipe : data_.recipes()) {
        authored.insert(recipe.outputItemId);
        for (const auto& ingredient : recipe.ingredients) {
            if (!ingredient.itemId.empty()) {
                authored.insert(ingredient.itemId);
            } else {
                for (const auto* candidate :
                     IngredientPool::candidateItems(items_, ingredient))
                    authored.insert(candidate->id);
            }
        }
    }
    for (const auto& recipe : data_.cookingRecipes()) {
        authored.insert(recipe.outputItemId);
        for (const auto& input : recipe.inputs) {
            if (!input.itemId.empty()) {
                authored.insert(input.itemId);
            } else {
                for (const auto* candidate :
                     IngredientPool::candidateItems(items_, input))
                    authored.insert(candidate->id);
            }
        }
    }
    for (const auto& kit : data_.itemKits())
        for (const auto& itemId : kit.fixedItemIds) authored.insert(itemId);
    for (const auto& quest : data_.quests()) {
        if (!quest.rewards.itemId.empty()) authored.insert(quest.rewards.itemId);
        for (const auto& objective : quest.objectives)
            if (!objective.itemId.empty()) authored.insert(objective.itemId);
    }
    for (const auto& animal : data_.animals()) {
        if (!animal.meatItemId.empty()) authored.insert(animal.meatItemId);
        if (!animal.produceItemId.empty()) authored.insert(animal.produceItemId);
        if (!animal.feedItemId.empty()) authored.insert(animal.feedItemId);
    }

    std::ostringstream out;
    out << "Item catalog coverage: pools=" << pools.size()
        << " authored-explicit=" << authored.size() << "\n";
    std::map<std::string, std::vector<std::string>> orphansByCategory;
    int pooled = 0;
    for (const auto& [id, item] : items_.items()) {
        if (item.unique || !item.shopEligible || item.category == "currency") continue;
        if (authored.contains(id)) continue;
        const auto* info = classifier_.itemInfo(id);
        if (info == nullptr) continue;
        bool reachable = false;
        for (const auto& filter : pools) {
            if (matches(item, filter, *info, filter.goldPerSpiritStone)) {
                reachable = true;
                break;
            }
        }
        if (reachable) ++pooled;
        else orphansByCategory[item.category].push_back(id);
    }
    out << "pooled-reachable=" << pooled << " orphaned=";
    std::size_t orphanCount = 0;
    for (const auto& [category, ids] : orphansByCategory) orphanCount += ids.size();
    out << orphanCount << "\n";
    for (const auto& [category, ids] : orphansByCategory) {
        out << "  " << category << " (" << ids.size() << "):";
        std::size_t shown = 0;
        for (const auto& id : ids) {
            if (shown >= 12) { out << " ..."; break; }
            out << " " << id;
            ++shown;
        }
        out << "\n";
    }
    return out.str();
}

std::uint64_t ItemCatalog::stableHash(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (const unsigned char ch : text) {
        hash ^= ch;
        hash *= 1099511628211ull;
    }
    return hash;
}

ItemPoolFilter ItemCatalog::filterFromBudget(const registry::ItemBudgetDefinition& budget,
                                             double goldPerSpiritStone, int tierShift,
                                             int tierFloor) {
    ItemPoolFilter filter;
    filter.tierMin = std::clamp(std::max(tierFloor, budget.tierMin + tierShift), 0, 12);
    filter.tierMax = std::clamp(std::max(filter.tierMin, budget.tierMax + tierShift), 0, 12);
    filter.categories = budget.categories;
    filter.powerClasses = budget.powerClasses;
    filter.combatStyles = budget.combatStyles;
    filter.minBand = budget.minBand;
    filter.maxBand = budget.maxBand;
    filter.bandWeights = budget.bandWeights;
    filter.maxNormalizedValue = budget.maxNormalizedValue;
    filter.goldPerSpiritStone = goldPerSpiritStone;
    filter.requireShopEligible = true;
    filter.excludeUnique = true;
    filter.excludedIds = budget.excludedIds;
    filter.guaranteedIds = budget.featuredIds;
    return filter;
}

} // namespace terra::systems
