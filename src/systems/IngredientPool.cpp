#include "IngredientPool.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace terra::systems {
namespace {

struct Selector {
    std::string itemId;
    std::vector<std::string> tags;
    std::vector<std::string> categories;
    int tierMin{-1};
    int tierMax{-1};
};

Selector selectorFor(const registry::RecipeIngredient& ingredient) {
    return {ingredient.itemId, ingredient.tags, ingredient.categories,
            ingredient.tierMin, ingredient.tierMax};
}

Selector selectorFor(const registry::CookingIngredient& ingredient) {
    return {ingredient.itemId, ingredient.tags, ingredient.categories,
            ingredient.tierMin, ingredient.tierMax};
}

std::string lowerCopy(std::string text) {
    for (char& ch : text)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return text;
}

bool containsAny(const std::string& haystack, const std::vector<std::string>& needles) {
    for (const auto& needle : needles)
        if (haystack.find(needle) != std::string::npos) return true;
    return false;
}

bool hasTag(const std::vector<std::string>& tags, const std::string& tag) {
    return std::find(tags.begin(), tags.end(), tag) != tags.end();
}

bool matchesSelector(const core::ItemDefinition& item, const Selector& selector) {
    if (!selector.itemId.empty()) return item.id == selector.itemId;
    if (selector.tags.empty() && selector.categories.empty() &&
        selector.tierMin < 0 && selector.tierMax < 0)
        return false;
    if (selector.tierMin >= 0 && item.tier < selector.tierMin) return false;
    if (selector.tierMax >= 0 && item.tier > selector.tierMax) return false;
    if (!selector.categories.empty() &&
        std::find(selector.categories.begin(), selector.categories.end(),
                  item.category) == selector.categories.end())
        return false;
    if (!selector.tags.empty()) {
        const auto tags = IngredientPool::tagsForItem(item);
        for (const auto& tag : selector.tags)
            if (!hasTag(tags, tag)) return false;
    }
    return true;
}

std::vector<std::string> selectorLabelParts(const Selector& selector,
                                            const registry::ItemRegistry& items) {
    if (!selector.itemId.empty()) {
        const auto found = items.items().find(selector.itemId);
        return {found == items.items().end() ? selector.itemId : found->second.name};
    }
    std::string label = "any ";
    if (!selector.categories.empty())
        label += selector.categories.front();
    else
        label += "ingredient";
    for (const auto& tag : selector.tags) label += " " + tag;
    if (selector.tierMin >= 0 || selector.tierMax >= 0) {
        label += " (tier ";
        label += selector.tierMin >= 0 ? std::to_string(selector.tierMin) : "0";
        label += "-";
        label += selector.tierMax >= 0 ? std::to_string(selector.tierMax) : "any";
        label += ")";
    }
    return {label};
}

std::map<std::string, int> remainingQuantities(const core::Inventory& inventory) {
    std::map<std::string, int> remaining;
    for (const auto& stack : inventory.stacks)
        if (stack.quantity > 0 && !stack.itemId.empty())
            remaining[stack.itemId] += stack.quantity;
    return remaining;
}

struct DemandResult {
    bool ok{true};
    std::string missing;
    std::vector<IngredientPlanEntry> entries;
    // itemId -> quantity to consume, deterministic by lowest tier/value/id.
    std::vector<std::pair<std::string, int>> take;
};

DemandResult planCookingDemand(const core::Inventory& inventory,
                         const registry::ItemRegistry& items,
                         const registry::CookingRecipeDefinition& recipe) {
    DemandResult result;
    auto remaining = remainingQuantities(inventory);
    for (const auto& input : recipe.inputs) {
        const Selector selector = selectorFor(input);
        IngredientPlanEntry entry;
        entry.label = selectorLabelParts(selector, items).front();
        entry.requiredQuantity = input.quantity;
        // Candidate list is useful even when the pack lacks the item.
        for (const auto& [itemId, definition] : items.items())
            if (matchesSelector(definition, selector)) entry.candidates.push_back(itemId);
        std::sort(entry.candidates.begin(), entry.candidates.end());
        if (!selector.itemId.empty()) {
            const int have = remaining.count(selector.itemId)
                ? remaining[selector.itemId] : 0;
            if (have < input.quantity) {
                result.ok = false;
                if (result.missing.empty()) result.missing = entry.label;
                entry.satisfied = false;
                entry.missingReason = "Need " + std::to_string(input.quantity) +
                    ", have " + std::to_string(have);
                result.entries.push_back(std::move(entry));
                continue;
            }
            remaining[selector.itemId] -= input.quantity;
            result.take.push_back({selector.itemId, input.quantity});
            entry.take.push_back({selector.itemId, input.quantity});
            entry.satisfied = true;
            result.entries.push_back(std::move(entry));
            continue;
        }
        std::vector<const core::ItemDefinition*> candidates;
        for (const auto& [itemId, quantity] : remaining) {
            if (quantity <= 0) continue;
            const auto found = items.items().find(itemId);
            if (found == items.items().end()) continue;
            if (matchesSelector(found->second, selector))
                candidates.push_back(&found->second);
        }
        std::sort(candidates.begin(), candidates.end(),
            [](const core::ItemDefinition* a, const core::ItemDefinition* b) {
                if (a->tier != b->tier) return a->tier < b->tier;
                if (a->value != b->value) return a->value < b->value;
                return a->id < b->id;
            });
        int need = input.quantity;
        for (const auto* candidate : candidates) {
            if (need <= 0) break;
            const int available = remaining[candidate->id];
            if (available <= 0) continue;
            const int used = std::min(need, available);
            remaining[candidate->id] -= used;
            need -= used;
            result.take.push_back({candidate->id, used});
            entry.take.push_back({candidate->id, used});
        }
        entry.satisfied = need <= 0;
        if (need > 0) {
            result.ok = false;
            if (result.missing.empty()) result.missing = entry.label;
            entry.missingReason = "Need " + std::to_string(need) +
                " more matching item(s)";
            result.entries.push_back(std::move(entry));
            continue;
        }
        result.entries.push_back(std::move(entry));
    }
    return result;
}

DemandResult planRecipeDemand(const core::Inventory& inventory,
                        const registry::ItemRegistry& items,
                        const registry::RecipeDefinition& recipe) {
    DemandResult result;
    auto remaining = remainingQuantities(inventory);
    for (const auto& input : recipe.ingredients) {
        const Selector selector = selectorFor(input);
        IngredientPlanEntry entry;
        entry.label = selectorLabelParts(selector, items).front();
        entry.requiredQuantity = input.quantity;
        for (const auto& [itemId, definition] : items.items())
            if (matchesSelector(definition, selector)) entry.candidates.push_back(itemId);
        std::sort(entry.candidates.begin(), entry.candidates.end());
        if (!selector.itemId.empty()) {
            const int have = remaining.count(selector.itemId)
                ? remaining[selector.itemId] : 0;
            if (have < input.quantity) {
                result.ok = false;
                if (result.missing.empty()) result.missing = entry.label;
                entry.missingReason = "Need " + std::to_string(input.quantity) +
                    ", have " + std::to_string(have);
                result.entries.push_back(std::move(entry));
                continue;
            }
            remaining[selector.itemId] -= input.quantity;
            result.take.push_back({selector.itemId, input.quantity});
            entry.take.push_back({selector.itemId, input.quantity});
            entry.satisfied = true;
            result.entries.push_back(std::move(entry));
            continue;
        }
        std::vector<const core::ItemDefinition*> candidates;
        for (const auto& [itemId, quantity] : remaining) {
            if (quantity <= 0) continue;
            const auto found = items.items().find(itemId);
            if (found == items.items().end()) continue;
            if (matchesSelector(found->second, selector))
                candidates.push_back(&found->second);
        }
        std::sort(candidates.begin(), candidates.end(),
            [](const core::ItemDefinition* a, const core::ItemDefinition* b) {
                if (a->tier != b->tier) return a->tier < b->tier;
                if (a->value != b->value) return a->value < b->value;
                return a->id < b->id;
            });
        int need = input.quantity;
        for (const auto* candidate : candidates) {
            if (need <= 0) break;
            const int available = remaining[candidate->id];
            if (available <= 0) continue;
            const int used = std::min(need, available);
            remaining[candidate->id] -= used;
            need -= used;
            result.take.push_back({candidate->id, used});
            entry.take.push_back({candidate->id, used});
        }
        entry.satisfied = need <= 0;
        if (need > 0) {
            result.ok = false;
            if (result.missing.empty()) result.missing = entry.label;
            entry.missingReason = "Need " + std::to_string(need) +
                " more matching item(s)";
            result.entries.push_back(std::move(entry));
            continue;
        }
        result.entries.push_back(std::move(entry));
    }
    return result;
}

} // namespace

std::vector<std::string> IngredientPool::tagsForItem(const core::ItemDefinition& item) {
    std::vector<std::string> tags;
    auto add = [&tags](const std::string& tag) {
        if (!tag.empty() && std::find(tags.begin(), tags.end(), tag) == tags.end())
            tags.push_back(tag);
    };
    for (const auto& tag : item.ingredientTags) add(tag);
    add(item.category);
    if (!item.toolCategory.empty()) add("tool:" + item.toolCategory);
    const std::string id = lowerCopy(item.id);
    const std::string name = lowerCopy(item.name);
    const bool prepared = id.starts_with("cooked_") || id.starts_with("qi_cooked_") ||
        id.starts_with("smoked_") || id.starts_with("salted_") ||
        id.find("stew") != std::string::npos || id.find("skillet") != std::string::npos ||
        id.find("omelette") != std::string::npos || id.find("skewer") != std::string::npos ||
        id.find("hotpot") != std::string::npos || id.find("feast") != std::string::npos ||
        name.find("roasted") != std::string::npos;
    if (!prepared && (containsAny(id, {"fish", "carp", "trout", "salmon", "eel"}) ||
                      containsAny(name, {"fish", "carp", "trout", "salmon"})))
        add("fish");
    if (!prepared && item.category == "food") {
        const bool meat = id.find("meat") != std::string::npos ||
            id == "venison" || id == "pork" || id == "beef" ||
            containsAny(name, {"meat", "venison", "pork", "beef"});
        if (meat) add("meat");
    }
    if (item.category == "ingredient") {
        const bool liquid = containsAny(id, {"water", "dew", "milk"}) ||
            containsAny(name, {"water", "dew", "milk"});
        if (liquid) add("liquid");
        else add("herb");
    }
    if (containsAny(id, {"water", "dew", "milk"}) ||
        containsAny(name, {"water", "dew", "milk"}))
        add("liquid");
    if (id.find("milk") != std::string::npos || id.find("cheese") != std::string::npos)
        add("dairy");
    if (id == "egg" || id.find("omelette") != std::string::npos) add("egg");
    if (containsAny(id, {"grain", "rice", "wheat", "flour"}) ||
        containsAny(name, {"grain", "rice", "wheat", "flour"}))
        add("grain");
    if (id.find("spice") != std::string::npos || id.find("pepper") != std::string::npos)
        add("spice");
    if (id.find("mushroom") != std::string::npos) add("mushroom");
    if (id == "honey") add("honey");
    if (id == "salt") add("salt");
    if (id.find("herb") != std::string::npos || name.find("herb") != std::string::npos)
        add("herb");
    if (id.find("flower") != std::string::npos || id.find("lotus") != std::string::npos ||
        id.find("blossom") != std::string::npos)
        add("flower");
    if (prepared) add("prepared");
    return tags;
}

bool IngredientPool::matchesItem(const core::ItemDefinition& item,
                                 const registry::RecipeIngredient& ingredient) {
    return matchesSelector(item, selectorFor(ingredient));
}

bool IngredientPool::matchesItem(const core::ItemDefinition& item,
                                 const registry::CookingIngredient& ingredient) {
    return matchesSelector(item, selectorFor(ingredient));
}

std::vector<const core::ItemDefinition*> IngredientPool::candidateItems(
        const registry::ItemRegistry& items,
        const registry::RecipeIngredient& ingredient) {
    std::vector<const core::ItemDefinition*> result;
    for (const auto& [id, item] : items.items()) {
        (void)id;
        if (matchesItem(item, ingredient)) result.push_back(&item);
    }
    std::sort(result.begin(), result.end(),
        [](const auto* a, const auto* b) { return a->id < b->id; });
    return result;
}

std::vector<const core::ItemDefinition*> IngredientPool::candidateItems(
        const registry::ItemRegistry& items,
        const registry::CookingIngredient& ingredient) {
    std::vector<const core::ItemDefinition*> result;
    for (const auto& [id, item] : items.items()) {
        (void)id;
        if (matchesItem(item, ingredient)) result.push_back(&item);
    }
    std::sort(result.begin(), result.end(),
        [](const auto* a, const auto* b) { return a->id < b->id; });
    return result;
}

std::vector<std::string> IngredientPool::candidateItemIds(
        const registry::ItemRegistry& items,
        const registry::RecipeIngredient& ingredient) {
    std::vector<std::string> result;
    for (const auto* item : candidateItems(items, ingredient)) result.push_back(item->id);
    return result;
}

std::string IngredientPool::label(const registry::RecipeIngredient& ingredient,
                                  const registry::ItemRegistry& items) {
    return selectorLabelParts(selectorFor(ingredient), items).front();
}

std::string IngredientPool::label(const registry::CookingIngredient& ingredient,
                                  const registry::ItemRegistry& items) {
    return selectorLabelParts(selectorFor(ingredient), items).front();
}

bool IngredientPool::hasCookingIngredients(const core::Inventory& inventory,
                                           const registry::ItemRegistry& items,
                                           const registry::CookingRecipeDefinition& recipe,
                                           std::string* missing) {
    const auto plan = planCookingDemand(inventory, items, recipe);
    if (!plan.ok && missing != nullptr) *missing = plan.missing;
    return plan.ok;
}

bool IngredientPool::consumeCookingIngredients(core::Inventory& inventory,
                                               const registry::ItemRegistry& items,
                                               const registry::CookingRecipeDefinition& recipe) {
    const auto plan = planCookingDemand(inventory, items, recipe);
    if (!plan.ok) return false;
    // Aggregate duplicate item ids (two selectors can draw from one stack).
    std::map<std::string, int> totals;
    for (const auto& [itemId, quantity] : plan.take) totals[itemId] += quantity;
    for (const auto& [itemId, quantity] : totals) {
        const auto found = items.items().find(itemId);
        if (found == items.items().end()) return false;
        if (!inventory.remove(itemId, quantity, found->second.weight)) return false;
    }
    return true;
}

IngredientPlan IngredientPool::planCooking(
        const core::Inventory& inventory, const registry::ItemRegistry& items,
        const registry::CookingRecipeDefinition& recipe) {
    const auto demand = planCookingDemand(inventory, items, recipe);
    IngredientPlan plan;
    plan.ok = demand.ok;
    plan.missing = demand.missing;
    plan.entries = demand.entries;
    return plan;
}

IngredientPlan IngredientPool::planRecipe(
        const core::Inventory& inventory, const registry::ItemRegistry& items,
        const registry::RecipeDefinition& recipe) {
    const auto demand = planRecipeDemand(inventory, items, recipe);
    IngredientPlan plan;
    plan.ok = demand.ok;
    plan.missing = demand.missing;
    plan.entries = demand.entries;
    return plan;
}

} // namespace terra::systems
