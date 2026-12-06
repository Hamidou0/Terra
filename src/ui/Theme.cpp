#include "Theme.h"

#include "app/GameSession.h"

#include <imgui.h>
#include <algorithm>
#include <string>

namespace terra::ui {

void beginMainScreen(const char* name) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x,
        viewport->WorkPos.y + GlobalHudHeight), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x,
        std::max(1.0f, viewport->WorkSize.y - GlobalHudHeight)), ImGuiCond_Always);
    ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
}

void beginScrollableContent(const char* childId, float height) {
    ImGui::BeginChild(childId, ImVec2(0.0f, height), ImGuiChildFlags_None,
        ImGuiWindowFlags_AlwaysVerticalScrollbar);
}

void endScrollableContent() {
    ImGui::EndChild();
}

void drawScreenNav(app::AppScreen& screen, app::AppScreen current) {
    struct NavItem {
        const char* label;
        app::AppScreen target;
    };
    const NavItem items[] = {
        {"Character", app::AppScreen::CharacterSheet},
        {"Inventory", app::AppScreen::Inventory},
        {"Crafting", app::AppScreen::Crafting},
        {"Cultivation", app::AppScreen::Cultivation},
        {"World", app::AppScreen::World},
        {"Main Menu", app::AppScreen::MainMenu},
    };
    bool first = true;
    for (const auto& item : items) {
        if (!first) ImGui::SameLine();
        first = false;
        const bool isCurrent = item.target == current;
        if (isCurrent) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.31f, 0.13f, 1.0f));
            ImGui::BeginDisabled(true);
        }
        if (ImGui::Button(item.label)) screen = item.target;
        if (isCurrent) {
            ImGui::EndDisabled();
            ImGui::PopStyleColor();
        }
    }
    ImGui::Separator();
}

void sectionHeading(const char* text) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.82f, 0.65f, 0.29f, 1.0f), "%s", text);
    ImGui::Separator();
}

std::string formatDuration(double hours) {
    const int minutes = static_cast<int>(std::lround(std::max(0.0, hours) * 60.0));
    if (minutes < 60) return std::to_string(minutes) + "m";
    const int wholeHours = minutes / 60;
    const int rest = minutes % 60;
    return rest == 0 ? std::to_string(wholeHours) + "h"
        : std::to_string(wholeHours) + "h " + std::to_string(rest) + "m";
}

RarityColors rarityColor(const char* rarity) {
    const std::string value = rarity == nullptr ? "" : rarity;
    if (value == "legendary") return {0.95f, 0.72f, 0.25f};
    if (value == "epic") return {0.78f, 0.55f, 0.95f};
    if (value == "rare") return {0.45f, 0.70f, 0.95f};
    if (value == "uncommon") return {0.45f, 0.85f, 0.55f};
    if (value == "precious") return {0.55f, 0.85f, 0.90f};
    return {0.88f, 0.86f, 0.80f};
}

void applyTerraTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.ChildRounding = 5.0f;
    style.FrameRounding = 5.0f;
    style.GrabRounding = 5.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.TabRounding = 5.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.ScrollbarSize = 13.0f;
    style.WindowPadding = ImVec2(14.0f, 12.0f);
    style.FramePadding = ImVec2(9.0f, 5.0f);
    style.ItemSpacing = ImVec2(9.0f, 7.0f);
    style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    style.CellPadding = ImVec2(7.0f, 4.0f);

    auto& colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.045f, 0.048f, 0.068f, 1.00f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.065f, 0.070f, 0.092f, 1.00f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.075f, 0.078f, 0.100f, 0.98f);
    colors[ImGuiCol_Border] = ImVec4(0.35f, 0.42f, 0.30f, 1.00f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.07f, 0.07f, 0.09f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.38f, 0.27f, 0.10f, 1.00f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.07f, 0.07f, 0.09f, 1.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.10f, 0.12f, 0.16f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.15f, 0.24f, 0.22f, 1.00f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.17f, 0.32f, 0.28f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.14f, 0.23f, 0.20f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.20f, 0.36f, 0.30f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.42f, 0.31f, 0.13f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.16f, 0.27f, 0.24f, 1.00f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.22f, 0.40f, 0.34f, 1.00f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.38f, 0.30f, 0.14f, 1.00f);
    colors[ImGuiCol_Tab] = ImVec4(0.075f, 0.085f, 0.105f, 1.00f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.24f, 0.42f, 0.35f, 1.00f);
    colors[ImGuiCol_TabSelected] = ImVec4(0.30f, 0.24f, 0.10f, 1.00f);
    colors[ImGuiCol_TabSelectedOverline] = ImVec4(0.82f, 0.65f, 0.29f, 1.00f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.05f, 0.055f, 0.07f, 0.60f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.25f, 0.30f, 0.26f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.35f, 0.44f, 0.36f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.55f, 0.42f, 0.20f, 1.00f);
    colors[ImGuiCol_TableHeaderBg] = ImVec4(0.14f, 0.18f, 0.17f, 1.00f);
    colors[ImGuiCol_TableBorderStrong] = ImVec4(0.18f, 0.38f, 0.31f, 1.00f);
    colors[ImGuiCol_TableBorderLight] = ImVec4(0.12f, 0.24f, 0.20f, 1.00f);
    colors[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_TableRowBgAlt] = ImVec4(0.10f, 0.11f, 0.13f, 0.45f);
    colors[ImGuiCol_Text] = ImVec4(0.91f, 0.89f, 0.84f, 1.00f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.52f, 0.51f, 0.48f, 1.00f);
    colors[ImGuiCol_Separator] = ImVec4(0.28f, 0.30f, 0.26f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.82f, 0.65f, 0.29f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.72f, 0.57f, 0.26f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.90f, 0.72f, 0.34f, 1.00f);
}

} // namespace terra::ui
