#pragma once

#include "core/Inventory.h"
#include "registry/Definitions.h"
#include "registry/ItemRegistry.h"

#include <string>
#include <vector>

namespace terra::systems {

struct IngredientPlanEntry {
    std::string label;
    int requiredQuantity{0};
    bool satisfied{false};
    std::string missingReason;
    // Deterministic itemId -> quantity that this selector will consume.
    std::vector<std::pair<std::string, int>> take;
    // Matching candidate ids regardless of current stock (for substitution UI).
    std::vector<std::string> candidates;
};

struct IngredientPlan {
    bool ok{false};
    std::vector<IngredientPlanEntry> entries;
    std::string missing;
};

// Resolves authored ingredient selectors (tags/categories/tier range) and
// explicit item ids against the item catalog, and handles deterministic
// cooking ingredient availability/consumption. Explicit itemId always takes
// precedence as a pinned recipe key.
class IngredientPool {
public:
    static std::vector<std::string> tagsForItem(const core::ItemDefinition& item);
    static bool matchesItem(const core::ItemDefinition& item,
                            const registry::RecipeIngredient& ingredient);
    static bool matchesItem(const core::ItemDefinition& item,
                            const registry::CookingIngredient& ingredient);

    static std::vector<const core::ItemDefinition*> candidateItems(
        const registry::ItemRegistry& items,
        const registry::RecipeIngredient& ingredient);
    static std::vector<const core::ItemDefinition*> candidateItems(
        const registry::ItemRegistry& items,
        const registry::CookingIngredient& ingredient);
    static std::vector<std::string> candidateItemIds(
        const registry::ItemRegistry& items,
        const registry::RecipeIngredient& ingredient);

    static std::string label(const registry::RecipeIngredient& ingredient,
                             const registry::ItemRegistry& items);
    static std::string label(const registry::CookingIngredient& ingredient,
                             const registry::ItemRegistry& items);

    // Simulates ingredient demand without mutating the pack. On failure
    // `missing` receives the first unmet explicit id or selector label.
    static bool hasCookingIngredients(const core::Inventory& inventory,
                                      const registry::ItemRegistry& items,
                                      const registry::CookingRecipeDefinition& recipe,
                                      std::string* missing = nullptr);
    static bool consumeCookingIngredients(core::Inventory& inventory,
                                          const registry::ItemRegistry& items,
                                          const registry::CookingRecipeDefinition& recipe);
    // Rich deterministic plan shared by UI previews and consumption.
    static IngredientPlan planCooking(const core::Inventory& inventory,
                                      const registry::ItemRegistry& items,
                                      const registry::CookingRecipeDefinition& recipe);
    // Same plan shape for authored recipe definitions (crafting panel UI).
    static IngredientPlan planRecipe(const core::Inventory& inventory,
                                     const registry::ItemRegistry& items,
                                     const registry::RecipeDefinition& recipe);
};

} // namespace terra::systems
