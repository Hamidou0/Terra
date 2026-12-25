#include "ItemFilter.h"

#include "app/GameSession.h"
#include "core/GameState.h"

#include <algorithm>
#include <cctype>
#include <imgui.h>
#include <set>
#include <vector>
#include <cmath>
#include <cstring>

namespace terra::ui {
namespace {

std::string lowered(std::string text) {
    for (char& ch : text)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return text;
}

bool comboSelect(const char* label, std::string& value,
                 const std::vector<std::string>& options) {
    std::vector<const char*> names;
    names.reserve(options.size());
    for (const auto& option : options) names.push_back(option.c_str());
    int index = 0;
    for (std::size_t i = 0; i < options.size(); ++i)
        if (options[i] == value) index = static_cast<int>(i);
    ImGui::SetNextItemWidth(150.0f);
    const bool changed = ImGui::Combo(label, &index, names.data(),
        static_cast<int>(names.size()));
    if (changed && index >= 0 && static_cast<std::size_t>(index) < options.size())
        value = options[static_cast<std::size_t>(index)];
    return changed;
}

} // namespace

bool itemMatchesFilter(const ItemFilterState& state, const core::ItemDefinition& definition,
                       const std::string& powerBand) {
    const std::string needle = lowered(state.search);
    if (!needle.empty() &&
        lowered(definition.name).find(needle) == std::string::npos &&
        lowered(definition.id).find(needle) == std::string::npos)
        return false;
    if (state.category != "All" && definition.category != state.category) return false;
    if (definition.tier < state.tierMin || definition.tier > state.tierMax) return false;
    if (state.rarity != "All" && definition.rarity != state.rarity) return false;
    if (state.powerBand != "All" && powerBand != state.powerBand) return false;
    if (state.element != "All" && definition.elementId != state.element) return false;
    if (state.source == 1 && definition.generated) return false;
    if (state.source == 2 && !definition.generated) return false;
    return true;
}

void drawItemFilterBar(ItemFilterState& state,
                       const std::unordered_map<std::string, core::ItemDefinition>& catalog,
                       const char* idSuffix) {
    const std::string suffix = idSuffix == nullptr ? "" : idSuffix;
    bool firstControl = true;
    const auto placeControl = [&firstControl](float controlWidth) {
        if (firstControl) {
            firstControl = false;
            return;
        }
        const float left = ImGui::GetWindowPos().x +
            ImGui::GetWindowContentRegionMin().x;
        const float right = ImGui::GetWindowPos().x +
            ImGui::GetWindowContentRegionMax().x;
        const float previousRight = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
        const float cursor = ImGui::GetCursorScreenPos().x;
       // if (cursor <= left + 1.0f) return;
        if (cursor + controlWidth + ImGui::GetStyle().ItemSpacing.x < right - previousRight)
            ImGui::SameLine();
        else
            ImGui::NewLine();
    };
    std::set<std::string> categories{"All"};
    std::set<std::string> elements{"All"};
    for (const auto& [id, definition] : catalog) {
        (void)id;
        categories.insert(definition.category);
        if (!definition.elementId.empty()) elements.insert(definition.elementId);
    }
    placeControl(180.0f);
    ImGui::SetNextItemWidth(180.0f);
    ImGui::InputTextWithHint(("Search##filter" + suffix).c_str(), "Name or id...",
        state.search, sizeof(state.search));
    placeControl(150.0f);
    comboSelect(("Category##filter" + suffix).c_str(), state.category,
        std::vector<std::string>(categories.begin(), categories.end()));
    placeControl(150.0f);
    comboSelect(("Rarity##filter" + suffix).c_str(), state.rarity,
        {"All", "common", "uncommon", "rare", "epic", "legendary"});
    placeControl(150.0f);
    comboSelect(("Band##filter" + suffix).c_str(), state.powerBand,
        {"All", "bad", "common", "rare", "legendary"});
    placeControl(150.0f);
    comboSelect(("Element##filter" + suffix).c_str(), state.element,
        std::vector<std::string>(elements.begin(), elements.end()));
    placeControl(130.0f);
    const char* sourceModes[] = {"All items", "Authored", "Generated"};
    ImGui::SetNextItemWidth(130.0f);
    ImGui::Combo(("Source##filter" + suffix).c_str(), &state.source, sourceModes,
        IM_ARRAYSIZE(sourceModes));
    placeControl(150.0f);
    const char* sortModes[] = {"Name", "Category", "Tier", "Value", "Weight", "Quantity",
        "Norm. value", "Power band"};
    ImGui::SetNextItemWidth(150.0f);
    state.sort = std::clamp(state.sort, 0, 7);
    ImGui::Combo(("Sort##filter" + suffix).c_str(), &state.sort, sortModes,
        IM_ARRAYSIZE(sortModes));
    placeControl(130.0f);
    ImGui::Checkbox(("Ascending##filter" + suffix).c_str(), &state.ascending);
    placeControl(110.0f);
    ImGui::SetNextItemWidth(110.0f);
    ImGui::SliderInt(("Tier min##filter" + suffix).c_str(), &state.tierMin, 0, 4);
    placeControl(110.0f);
    ImGui::SetNextItemWidth(110.0f);
    ImGui::SliderInt(("Tier max##filter" + suffix).c_str(), &state.tierMax, 0, 4);
    if (state.tierMax < state.tierMin) state.tierMax = state.tierMin;
}

void saveItemFilter(core::GameState& state, const std::string& screenId,
                    const ItemFilterState& filter) {
    if (screenId.empty()) return;
    core::UiScreenFilterState saved;
    saved.search.assign(filter.search);
    saved.category = filter.category;
    saved.band = filter.powerBand;
    saved.sort = std::clamp(filter.sort, 0, 7);
    saved.sortAscending = filter.ascending;
    const bool isDefault = saved.search.empty() &&
        (saved.category.empty() || saved.category == "All") &&
        (saved.band.empty() || saved.band == "All") &&
        saved.sort == 0 && saved.sortAscending;
    if (isDefault) state.uiFilters.erase(screenId);
    else state.uiFilters[screenId] = std::move(saved);
}

bool loadItemFilter(const core::GameState& state, const std::string& screenId,
                    ItemFilterState& filter) {
    const auto found = state.uiFilters.find(screenId);
    if (found == state.uiFilters.end()) return false;
    std::memset(filter.search, 0, sizeof(filter.search));
    const std::string& search = found->second.search;
    const std::size_t searchLength = std::min(search.size(), sizeof(filter.search) - 1);
    for (std::size_t i = 0; i < searchLength; ++i) filter.search[i] = search[i];
    filter.category = found->second.category.empty() ? "All" : found->second.category;
    filter.powerBand = found->second.band.empty() ? "All" : found->second.band;
    filter.sort = std::clamp(found->second.sort, 0, 7);
    filter.ascending = found->second.sortAscending;
    return true;
}

double itemFilterNormalizedValue(const app::GameSession& session,
                                 const core::ItemDefinition& item,
                                 const std::string& instanceId) {
    return session.itemNormalizedValue(item.id, instanceId);
}

namespace {
double itemStatValue(const core::ItemDefinition& item, const char* key) {
    const auto found = item.stats.find(key);
    return found == item.stats.end() ? 0.0 : found->second;
}
}

void drawItemComparison(const app::GameSession& session,
                        const core::ItemDefinition& item,
                        const std::string& instanceId) {
    const auto& character = session.character();
    auto resolveEquipped = [&](const std::string& slot, core::ItemDefinition& out,
                               std::string& outName) -> bool {
        const auto equipped = character.inventory.equipmentSlots.find(slot);
        if (equipped == character.inventory.equipmentSlots.end() || equipped->second.empty())
            return false;
        for (const auto& stack : character.inventory.stacks) {
            if (stack.itemId != equipped->second && stack.instanceId != equipped->second) continue;
            if (stack.itemId == item.id && stack.instanceId == instanceId) return false;
            const auto view = session.itemDefinitionForStack(stack.itemId, stack.instanceId);
            if (!view) return false;
            out = *view;
            outName = view->name;
            return true;
        }
        return false;
    };

    std::string slot;
    if (item.category == "weapon") slot = "main_hand";
    else if (item.category == "armor" || item.category == "shield") slot = "body";
    else if (!item.toolCategory.empty()) slot = "tool_" + item.toolCategory;
    else if (item.category == "accessory") slot = "accessory";

    core::ItemDefinition equippedDef;
    std::string equippedName;
    const bool hasComparison = !slot.empty() && resolveEquipped(slot, equippedDef, equippedName);
    struct Row { const char* label; double now; double other; };
    std::vector<Row> rows;
    if (hasComparison) {
        if (item.category == "weapon") {
            rows.push_back({"Physical damage", item.physicalDamage, equippedDef.physicalDamage});
            rows.push_back({"Soul damage", item.soulDamage, equippedDef.soulDamage});
        } else if (item.category == "armor" || item.category == "shield") {
            rows.push_back({"Physical reduction %", item.physicalReductionPercent,
                            equippedDef.physicalReductionPercent});
            rows.push_back({"Soul reduction %", item.soulReductionPercent,
                            equippedDef.soulReductionPercent});
            rows.push_back({"Absorption cap", item.absorptionCap, equippedDef.absorptionCap});
        } else if (!item.toolCategory.empty()) {
            rows.push_back({"Tool power", item.toolPower, equippedDef.toolPower});
        } else {
            rows.push_back({"Value", static_cast<double>(item.value),
                            static_cast<double>(equippedDef.value)});
            rows.push_back({"Weight", static_cast<double>(item.weight),
                            static_cast<double>(equippedDef.weight)});
        }
    }
    const double nowNorm = itemFilterNormalizedValue(session, item, instanceId);
    const double otherNorm = hasComparison
        ? itemFilterNormalizedValue(session, equippedDef, {}) : 0.0;
    if (hasComparison) {
        ImGui::Separator();
        ImGui::TextDisabled("Compared with equipped %s:", equippedName.c_str());
        for (const auto& row : rows) {
            const double delta = row.now - row.other;
            const ImVec4 color = delta > 1.0e-6 ? ImVec4(0.45f, 0.85f, 0.50f, 1.0f)
                : delta < -1.0e-6 ? ImVec4(0.95f, 0.45f, 0.40f, 1.0f)
                : ImVec4(0.70f, 0.70f, 0.70f, 1.0f);
            ImGui::TextColored(color, "%s: %.2f (equipped %.2f, %+.2f)", row.label,
                row.now, row.other, delta);
        }
        if (nowNorm > 0.0 || otherNorm > 0.0) {
            const double delta = nowNorm - otherNorm;
            ImGui::TextDisabled("Normalized value: %.0f (equipped %.0f, %+.0f)", nowNorm,
                otherNorm, delta);
        }
    }
    ImGui::Separator();
    ImGui::TextDisabled("Normalized value: %.0f | weight %.2f", nowNorm, item.weight);
    const std::string summary = instanceId.empty()
        ? session.itemPowerSummary(item.id)
        : session.itemPowerSummaryForStack(item.id, instanceId);
    if (!summary.empty()) ImGui::TextDisabled("Power band: %s", summary.c_str());
}

std::string powerBandLegendText() {
    return "Power bands are relative to the item's class and realm tier, never a raw "
           "stat number. Bad sits below the class baseline; Common is near it; Rare "
           "and Legendary rise steadily above it (log-ratio style comparison). "
           "Tiers progress from Mortal through Qi Condensation, Foundation, and "
           "higher realms; an item's tier sets the baseline it is compared against. "
           "Economic rarity (common, uncommon, rare, epic, legendary) is a separate "
           "loot/value label and does not determine power band.";
}

void drawPowerBandLegendButton(const char* idSuffix) {
    const std::string suffix = idSuffix == nullptr ? "" : idSuffix;
    const std::string buttonLabel = "Power band legend##legend" + suffix;
    if (ImGui::SmallButton(buttonLabel.c_str()))
        ImGui::OpenPopup(("Power band legend##popup" + suffix).c_str());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("How relative power bands and economic rarity differ.");
    if (ImGui::BeginPopup(("Power band legend##popup" + suffix).c_str())) {
        ImGui::PushTextWrapPos(420.0f);
        ImGui::TextWrapped("%s", powerBandLegendText().c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndPopup();
    }
}

} // namespace terra::ui
