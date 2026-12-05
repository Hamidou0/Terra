#include "Theme.h"

#include <imgui.h>
#include <algorithm>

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

void applyTerraTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.PopupRounding = 3.0f;
    style.ScrollbarRounding = 3.0f;
    style.TabRounding = 3.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.WindowPadding = ImVec2(12.0f, 10.0f);
    style.FramePadding = ImVec2(8.0f, 4.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);

    auto& colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.055f, 0.075f, 1.00f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.070f, 0.070f, 0.090f, 1.00f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.070f, 0.070f, 0.090f, 0.98f);
    colors[ImGuiCol_Border] = ImVec4(0.18f, 0.44f, 0.34f, 1.00f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.08f, 0.08f, 0.10f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.42f, 0.30f, 0.12f, 1.00f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.08f, 0.08f, 0.10f, 1.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.12f, 0.13f, 0.16f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.18f, 0.27f, 0.24f, 1.00f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.20f, 0.36f, 0.30f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.16f, 0.26f, 0.23f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.23f, 0.40f, 0.34f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.30f, 0.52f, 0.42f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.18f, 0.30f, 0.26f, 1.00f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.25f, 0.44f, 0.37f, 1.00f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.32f, 0.55f, 0.45f, 1.00f);
    colors[ImGuiCol_Tab] = ImVec4(0.12f, 0.14f, 0.16f, 1.00f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.28f, 0.47f, 0.40f, 1.00f);
    colors[ImGuiCol_TabSelected] = ImVec4(0.22f, 0.38f, 0.32f, 1.00f);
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
