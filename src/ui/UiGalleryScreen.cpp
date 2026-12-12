#include "UiGalleryScreen.h"

#include "Theme.h"
#include "components/Modal.h"
#include "components/Panel.h"
#include "components/SplitPane.h"
#include "components/Widgets.h"
#include "theme/Tokens.h"

#include <imgui.h>
#include <array>
#include <string>

namespace terra::ui {

void UiGalleryScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    (void)session;
    beginMainScreen("UI Gallery");
    pageHeader("UI Gallery", "Design-system reference: tokens, components, and layouts");
    if (ImGui::Button("Back to Main Menu")) screen = app::AppScreen::MainMenu;
    ImGui::Separator();

    sectionHeader("Palette");
    const struct Swatch { const char* name; ImVec4 color; } swatches[] = {
        {"Ink 900", tokens::Ink900}, {"Ink 800", tokens::Ink800},
        {"Ink 700", tokens::Ink700}, {"Jade 500", tokens::Jade500},
        {"Jade 300", tokens::Jade300}, {"Gold 500", tokens::Gold500},
        {"Gold 300", tokens::Gold300}, {"Paper 100", tokens::Paper100},
        {"Paper 300", tokens::Paper300}, {"Cinnabar", tokens::Cinnabar},
        {"Success", tokens::Success}, {"Warning", tokens::Warning},
    };
    int swatchIndex = 0;
    for (const auto& swatch : swatches) {
        if (swatchIndex > 0) ImGui::SameLine();
        ImGui::PushID(swatchIndex);
        ImGui::ColorButton("##swatch", swatch.color, ImGuiColorEditFlags_NoTooltip,
            ImVec2(34.0f, 22.0f));
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", swatch.name);
        ImGui::PopID();
        ++swatchIndex;
    }

    sectionHeader("Icons");
    const struct IconEntry { Icon icon; const char* label; } icons[] = {
        {Icon::Character, "Character"}, {Icon::Inventory, "Inventory"},
        {Icon::Cultivation, "Cultivation"}, {Icon::Crafting, "Crafting"},
        {Icon::World, "World"}, {Icon::Settings, "Settings"},
        {Icon::Save, "Save"}, {Icon::Menu, "Menu"},
        {Icon::Clock, "Clock"}, {Icon::Gold, "Gold"},
        {Icon::Stone, "Stone"}, {Icon::Weight, "Weight"},
        {Icon::Heart, "Heart"}, {Icon::Compass, "Compass"},
        {Icon::Map, "Map"},
    };
    int iconIndex = 0;
    for (const auto& entry : icons) {
        if (iconIndex > 0) ImGui::SameLine();
        const ImVec2 position = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(26.0f, 26.0f));
        drawIcon(ImGui::GetWindowDrawList(), entry.icon,
            ImVec2(position.x + 13.0f, position.y + 13.0f), 18.0f,
            tokens::toU32(tokens::Paper100));
        ImGui::SameLine();
        ImGui::TextUnformatted(entry.label);
        ImGui::SameLine(0.0f, 22.0f);
        ++iconIndex;
    }

    sectionHeader("Buttons");
    actionButton("Primary", ActionVariant::Primary);
    ImGui::SameLine();
    actionButton("Secondary", ActionVariant::Secondary);
    ImGui::SameLine();
    actionButton("Danger", ActionVariant::Danger);
    ImGui::SameLine();
    actionButton("Disabled", ActionVariant::Secondary, ImVec2(0.0f, 0.0f), false,
        "Hover to see the disabled reason.");

    sectionHeader("Bars and seals");
    statBar("Physical HP", 72.0, 100.0, nullptr, tokens::Jade500);
    statBar("Qi", 14.5, 40.0, nullptr, tokens::Gold500);
    sealBadge("ALCHEMY");
    ImGui::SameLine();
    sealBadge("BREAKTHROUGH");
    ImGui::SameLine();
    sealBadge("WORLD");

    sectionHeader("Panels");
    beginPanel("gallery-panel", "Panel title", ImVec2(0.0f, 96.0f), true);
    ImGui::TextWrapped("Panels own their own scroll region and draw restrained corner "
        "ornamentation. Content never scrolls the outer page.");
    ImGui::TextDisabled("A muted caption line.");
    endPanel();

    sectionHeader("Split pane");
    beginSplitPane(split_, 150.0f, 220.0f, 220.0f);
    beginSplitPaneFirst(split_, "gallery-split-first");
    ImGui::TextWrapped("First pane. Drag the divider to resize.");
    endSplitPaneFirst();
    splitPaneDivider(split_, "##gallery-divider");
    beginSplitPaneSecond(split_, "gallery-split-second");
    ImGui::TextWrapped("Second pane keeps the remaining width.");
    endSplitPaneSecond();

    sectionHeader("Table");
    if (ImGui::BeginTable("gallery-table", 3,
            ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Grade");
        ImGui::TableSetupColumn("Value");
        ImGui::TableHeadersRow();
        const std::array<std::array<const char*, 3>, 3> rows = {{
            {{"Strength", "B", "12.4"}},
            {{"Insight", "A", "9.1"}},
            {{"Qi Control", "C", "5.6"}},
        }};
        for (const auto& row : rows) {
            ImGui::TableNextRow();
            for (const char* cell : row) {
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(cell);
            }
        }
        ImGui::EndTable();
    }

    sectionHeader("Modal");
    if (actionButton("Open modal", ActionVariant::Primary)) modalOpen_ = true;
    if (beginModal("Gallery modal", modalOpen_, ImVec2(420.0f, 0.0f))) {
        ImGui::TextWrapped("Modals share the same ink surface and border tokens.");
        if (actionButton("Close", ActionVariant::Primary)) {
            modalOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        endModal();
    }

    ImGui::End();
}

} // namespace terra::ui
