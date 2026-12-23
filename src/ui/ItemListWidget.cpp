#include "ItemListWidget.h"

#include "Theme.h"
#include "theme/Assets.h"
#include "visuals/BiomeLook.h"

#include <imgui.h>

namespace terra::ui {

std::string itemListDisplayName(const app::GameSession& session,
                                const core::ItemDefinition& item,
                                const std::string& itemId,
                                const std::string& instanceId) {
    const auto* crafted = instanceId.empty() ? nullptr : session.craftedItem(instanceId);
    std::string name = crafted ? crafted->name : item.name;
    const std::string materialName = session.materialDisplayName(itemId);
    if (!materialName.empty()) name = materialName;
    return name;
}

std::string itemListRarity(const app::GameSession& session,
                           const core::ItemDefinition& item,
                           const std::string& instanceId) {
    const auto* crafted = instanceId.empty() ? nullptr : session.craftedItem(instanceId);
    return crafted ? crafted->rarity : item.rarity;
}

bool drawItemListIdentityCell(const ItemListRowView& row, const Assets* assets,
                              bool selected, bool useSelectable) {
    ImGui::PushID(row.key.c_str());
    if (assets != nullptr) {
        const std::string iconName = visuals::itemIconName(row.itemId, row.category);
        if (const ImTextureID icon = assets->texture(iconName.c_str()); icon != 0) {
            ImGui::Image(icon, ImVec2(24.0f, 24.0f));
            ImGui::SameLine();
        }
    }
    const auto color = rarityColor(row.rarity.c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(color.r, color.g, color.b, 1.0f));
    bool clicked = false;
    if (useSelectable)
        clicked = ImGui::Selectable(row.displayName.c_str(), selected,
            ImGuiSelectableFlags_SpanAllColumns);
    else
        ImGui::TextUnformatted(row.displayName.c_str());
    ImGui::PopStyleColor();
    if (row.rarity == "uncommon" || row.rarity == "rare" ||
        row.rarity == "epic" || row.rarity == "legendary" ||
        row.rarity == "precious") {
        const ImVec2 rowMin = ImGui::GetItemRectMin();
        const ImVec2 rowMax = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(rowMin.x, rowMax.y - 2.0f), ImVec2(rowMax.x, rowMax.y),
            ImGui::ColorConvertFloat4ToU32(ImVec4(color.r, color.g, color.b, 0.65f)));
    }
    if (row.unidentified) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.84f, 0.66f, 0.34f, 1.0f), "(unknown)");
    }
    ImGui::PopID();
    return clicked;
}

} // namespace terra::ui
