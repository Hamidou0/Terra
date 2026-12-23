#include "RecipePanel.h"

#include "Theme.h"
#include "theme/Tokens.h"
#include "systems/IngredientPool.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace terra::ui {
namespace {

std::string lowerText(std::string text) {
    for (char& ch : text)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return text;
}

bool containsLower(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    return lowerText(haystack).find(needle) != std::string::npos;
}

std::string itemName(const app::GameSession& session, const std::string& itemId) {
    const auto found = session.items().items().find(itemId);
    return found == session.items().items().end() ? itemId : found->second.name;
}

void drawPlan(const app::GameSession& session, const systems::IngredientPlan& plan) {
    if (plan.entries.empty()) {
        ImGui::TextDisabled("No ingredient selectors are authored for this recipe.");
        return;
    }
    for (const auto& entry : plan.entries) {
        ImGui::PushID(entry.label.c_str());
        if (entry.satisfied)
            ImGui::TextColored(tokens::Success, "%s x%d: ready", entry.label.c_str(),
                entry.requiredQuantity);
        else
            ImGui::TextColored(tokens::Warning, "%s x%d: missing", entry.label.c_str(),
                entry.requiredQuantity);
        if (!entry.candidates.empty()) {
            std::string candidates;
            for (const auto& id : entry.candidates) {
                if (!candidates.empty()) candidates += ", ";
                candidates += itemName(session, id);
            }
            ImGui::TextDisabled("  accepts: %s", candidates.c_str());
        }
        if (!entry.take.empty()) {
            std::string take;
            for (const auto& [id, quantity] : entry.take) {
                if (!take.empty()) take += ", ";
                take += std::to_string(quantity) + "x " + itemName(session, id);
            }
            ImGui::TextDisabled("  will consume: %s", take.c_str());
        }
        if (!entry.missingReason.empty())
            ImGui::TextColored(tokens::Warning, "  %s", entry.missingReason.c_str());
        ImGui::PopID();
    }
}

} // namespace

void drawRecipePanel(app::GameSession& session, RecipePanelState& state,
                     const std::string& idSuffix) {
    const auto& data = session.data();
    const auto& inventory = session.character().inventory;
    const std::string suffix = idSuffix.empty() ? "" : idSuffix;

    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputTextWithHint(("Search recipes##recipe-search" + suffix).c_str(),
        "Name, output, station...", state.search, sizeof(state.search));
    ImGui::SameLine();
    const char* filters[] = {"All recipes", "Craftable now", "Missing ingredients"};
    ImGui::SetNextItemWidth(170.0f);
    ImGui::Combo(("Availability##recipe-filter" + suffix).c_str(), &state.filter, filters,
        IM_ARRAYSIZE(filters));
    ImGui::SameLine();
    const char* stations[] = {"All stations", "Campfire", "Kitchen", "Any station"};
    ImGui::SetNextItemWidth(150.0f);
    ImGui::Combo(("Station##recipe-station" + suffix).c_str(), &state.station, stations,
        IM_ARRAYSIZE(stations));
    const std::string needle = lowerText(state.search);

    struct Row {
        std::string id;
        std::string name;
        std::string kind;
        std::string output;
        std::string station;
        int tier{0};
        bool known{true};
        bool available{false};
        systems::IngredientPlan plan;
    };
    std::vector<Row> rows;
    for (const auto& recipe : data.recipes()) {
        Row row;
        row.id = "recipe:" + recipe.id;
        row.name = recipe.name.empty() ? recipe.outputItemId : recipe.name;
        row.kind = "Crafting" + (recipe.category.empty() ? std::string{} : " / " + recipe.category);
        row.output = itemName(session, recipe.outputItemId);
        row.station = "Crafting station";
        if (const auto out = session.items().items().find(recipe.outputItemId);
            out != session.items().items().end())
            row.tier = out->second.tier;
        row.plan = systems::IngredientPool::planRecipe(inventory, session.items(), recipe);
        row.available = row.plan.ok;
        rows.push_back(std::move(row));
    }
    for (const auto& recipe : data.cookingRecipes()) {
        Row row;
        row.id = "cook:" + recipe.id;
        row.name = recipe.name;
        row.kind = "Cooking";
        row.output = itemName(session, recipe.outputItemId);
        row.station = recipe.station == "campfire" ? "Campfire"
            : recipe.station == "kitchen" ? "Kitchen"
            : recipe.station == "any" ? "Any station" : recipe.station;
        if (const auto out = session.items().items().find(recipe.outputItemId);
            out != session.items().items().end())
            row.tier = out->second.tier;
        row.plan = systems::IngredientPool::planCooking(inventory, session.items(), recipe);
        row.available = row.plan.ok;
        rows.push_back(std::move(row));
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        if (a.available != b.available) return a.available > b.available;
        if (a.name != b.name) return a.name < b.name;
        return a.id < b.id;
    });

    int shown = 0;
    for (const auto& row : rows) {
        if (state.filter == 1 && !row.available) continue;
        if (state.filter == 2 && row.available) continue;
        if (state.station == 1 && row.station != "Campfire") continue;
        if (state.station == 2 && row.station != "Kitchen") continue;
        if (state.station == 3 && row.station != "Any station" && row.station != "Crafting station")
            continue;
        if (!needle.empty() && !containsLower(row.name, needle) &&
            !containsLower(row.output, needle) && !containsLower(row.kind, needle) &&
            !containsLower(row.station, needle) && !containsLower(row.id, needle))
            continue;
        ++shown;
        ImGui::PushID(row.id.c_str());
        ImGui::TextColored(row.available ? tokens::Success : tokens::Gold300,
            "%s — %s x1 (tier %d) [%s]", row.name.c_str(), row.output.c_str(), row.tier,
            row.kind.c_str());
        ImGui::TextDisabled("%s | %s", row.station.c_str(),
            row.available ? "craftable now" : "missing ingredients");
        if (ImGui::TreeNode("Ingredients and substitutions")) {
            drawPlan(session, row.plan);
            if (!row.available && !row.plan.missing.empty())
                ImGui::TextColored(tokens::Warning, "First missing requirement: %s",
                    row.plan.missing.c_str());
            ImGui::TreePop();
        }
        ImGui::PopID();
        ImGui::Separator();
    }
    if (shown == 0)
        ImGui::TextDisabled("No recipes match the current search and filters.");
}

} // namespace terra::ui
