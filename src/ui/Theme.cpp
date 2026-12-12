#include "Theme.h"

#include "theme/Tokens.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace terra::ui {
namespace {

float gInsetLeft = 0.0f;
float gInsetTop = 0.0f;

} // namespace

void setContentInset(float left, float top) {
    gInsetLeft = std::max(0.0f, left);
    gInsetTop = std::max(0.0f, top);
}

float contentInsetLeft() { return gInsetLeft; }
float contentInsetTop() { return gInsetTop; }

void beginMainScreen(const char* name) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + gInsetLeft,
        viewport->WorkPos.y + gInsetTop), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(std::max(1.0f, viewport->WorkSize.x - gInsetLeft),
        std::max(1.0f, viewport->WorkSize.y - gInsetTop)), ImGuiCond_Always);
    ImGui::Begin(name, nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus);
}

void beginScrollableContent(const char* childId, float height) {
    ImGui::BeginChild(childId, ImVec2(0.0f, height), ImGuiChildFlags_None,
        ImGuiWindowFlags_AlwaysVerticalScrollbar);
}

void endScrollableContent() {
    ImGui::EndChild();
}

void drawScreenNav(app::AppScreen& screen, app::AppScreen current) {
    (void)screen;
    (void)current;
}

void sectionHeading(const char* text) {
    using namespace tokens;
    ImGui::Spacing();
    ImGui::TextColored(Gold500, "%s", text);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddLine(start, ImVec2(start.x + width * 0.32f, start.y), toU32(Jade500), 1.0f);
    draw->AddLine(ImVec2(start.x + width * 0.32f, start.y),
        ImVec2(start.x + width * 0.32f + 6.0f, start.y), toU32(Gold500), 1.0f);
    ImGui::Dummy(ImVec2(0.0f, 2.0f));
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
    using namespace tokens;
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = RadiusWindow;
    style.ChildRounding = RadiusPanel;
    style.FrameRounding = RadiusSmall;
    style.GrabRounding = RadiusSmall;
    style.PopupRounding = RadiusPanel;
    style.ScrollbarRounding = RadiusPanel;
    style.TabRounding = RadiusSmall;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.ScrollbarSize = 13.0f;
    style.WindowPadding = ImVec2(Space4, Space3);
    style.FramePadding = ImVec2(9.0f, 5.0f);
    style.ItemSpacing = ImVec2(9.0f, 7.0f);
    style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    style.CellPadding = ImVec2(7.0f, 4.0f);
    style.SeparatorTextBorderSize = 1.0f;

    auto& colors = style.Colors;
    colors[ImGuiCol_WindowBg] = Ink900;
    colors[ImGuiCol_ChildBg] = Ink800;
    colors[ImGuiCol_PopupBg] = withAlpha(Ink800, 0.98f);
    colors[ImGuiCol_Border] = withAlpha(Jade500, 0.75f);
    colors[ImGuiCol_BorderShadow] = Transparent;
    colors[ImGuiCol_TitleBg] = Ink800;
    colors[ImGuiCol_TitleBgActive] = Gold700;
    colors[ImGuiCol_MenuBarBg] = Ink800;
    colors[ImGuiCol_FrameBg] = Ink700;
    colors[ImGuiCol_FrameBgHovered] = withAlpha(Jade500, 0.55f);
    colors[ImGuiCol_FrameBgActive] = withAlpha(Jade500, 0.80f);
    colors[ImGuiCol_Button] = Ink700;
    colors[ImGuiCol_ButtonHovered] = withAlpha(Jade500, 0.85f);
    colors[ImGuiCol_ButtonActive] = Gold700;
    colors[ImGuiCol_Header] = withAlpha(Jade500, 0.55f);
    colors[ImGuiCol_HeaderHovered] = withAlpha(Jade500, 0.80f);
    colors[ImGuiCol_HeaderActive] = Gold700;
    colors[ImGuiCol_Tab] = Ink800;
    colors[ImGuiCol_TabHovered] = withAlpha(Jade500, 0.75f);
    colors[ImGuiCol_TabSelected] = withAlpha(Gold700, 0.90f);
    colors[ImGuiCol_TabSelectedOverline] = Gold500;
    colors[ImGuiCol_TabDimmed] = Ink800;
    colors[ImGuiCol_TabDimmedSelected] = withAlpha(Gold700, 0.55f);
    colors[ImGuiCol_ScrollbarBg] = withAlpha(Ink900, 0.60f);
    colors[ImGuiCol_ScrollbarGrab] = withAlpha(Jade500, 0.75f);
    colors[ImGuiCol_ScrollbarGrabHovered] = Jade500;
    colors[ImGuiCol_ScrollbarGrabActive] = Gold500;
    colors[ImGuiCol_TableHeaderBg] = Ink700;
    colors[ImGuiCol_TableBorderStrong] = withAlpha(Jade500, 0.65f);
    colors[ImGuiCol_TableBorderLight] = withAlpha(Jade500, 0.30f);
    colors[ImGuiCol_TableRowBg] = Transparent;
    colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.025f);
    colors[ImGuiCol_Text] = Paper100;
    colors[ImGuiCol_TextDisabled] = Paper500;
    colors[ImGuiCol_Separator] = withAlpha(Jade500, 0.55f);
    colors[ImGuiCol_SeparatorHovered] = Jade300;
    colors[ImGuiCol_SeparatorActive] = Gold500;
    colors[ImGuiCol_CheckMark] = Gold500;
    colors[ImGuiCol_SliderGrab] = Gold700;
    colors[ImGuiCol_SliderGrabActive] = Gold300;
    colors[ImGuiCol_PlotHistogram] = Jade500;
    colors[ImGuiCol_PlotHistogramHovered] = Jade300;
    colors[ImGuiCol_TextSelectedBg] = withAlpha(Jade500, 0.45f);
    colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.02f, 0.025f, 0.03f, 0.72f);
    colors[ImGuiCol_NavHighlight] = Gold500;
}

} // namespace terra::ui
