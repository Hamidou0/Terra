#include "ItemFilter.h"

#include <algorithm>
#include <cctype>
#include <imgui.h>
#include <set>
#include <vector>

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
    std::set<std::string> categories{"All"};
    std::set<std::string> elements{"All"};
    for (const auto& [id, definition] : catalog) {
        (void)id;
        categories.insert(definition.category);
        if (!definition.elementId.empty()) elements.insert(definition.elementId);
    }
    ImGui::SetNextItemWidth(180.0f);
    ImGui::InputTextWithHint(("Search##filter" + suffix).c_str(), "Name or id...",
        state.search, sizeof(state.search));
    ImGui::SameLine();
    comboSelect(("Category##filter" + suffix).c_str(), state.category,
        std::vector<std::string>(categories.begin(), categories.end()));
    ImGui::SameLine();
    comboSelect(("Rarity##filter" + suffix).c_str(), state.rarity,
        {"All", "common", "uncommon", "rare", "epic", "legendary"});
    ImGui::SameLine();
    comboSelect(("Band##filter" + suffix).c_str(), state.powerBand,
        {"All", "bad", "common", "rare", "legendary"});
    ImGui::SameLine();
    comboSelect(("Element##filter" + suffix).c_str(), state.element,
        std::vector<std::string>(elements.begin(), elements.end()));
    ImGui::SameLine();
    const char* sourceModes[] = {"All items", "Authored", "Generated"};
    ImGui::SetNextItemWidth(130.0f);
    ImGui::Combo(("Source##filter" + suffix).c_str(), &state.source, sourceModes,
        IM_ARRAYSIZE(sourceModes));
    ImGui::SameLine();
    const char* sortModes[] = {"Name", "Category", "Tier", "Value", "Weight", "Quantity"};
    ImGui::SetNextItemWidth(130.0f);
    state.sort = std::clamp(state.sort, 0, 5);
    ImGui::Combo(("Sort##filter" + suffix).c_str(), &state.sort, sortModes,
        IM_ARRAYSIZE(sortModes));
    ImGui::SetNextItemWidth(110.0f);
    ImGui::SliderInt(("Tier min##filter" + suffix).c_str(), &state.tierMin, 0, 4);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    ImGui::SliderInt(("Tier max##filter" + suffix).c_str(), &state.tierMax, 0, 4);
    if (state.tierMax < state.tierMin) state.tierMax = state.tierMin;
}

} // namespace terra::ui
