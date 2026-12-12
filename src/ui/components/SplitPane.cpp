#include "SplitPane.h"

#include "theme/Tokens.h"

#include <algorithm>

namespace terra::ui {
namespace {

constexpr float kDividerWidth = 7.0f;

} // namespace

void beginSplitPane(SplitPaneState& state, float height, float minimumFirst,
                    float minimumSecond) {
    state.totalWidth = ImGui::GetContentRegionAvail().x;
    state.height = height > 0.0f ? height : ImGui::GetContentRegionAvail().y;
    state.minimumFirst = minimumFirst;
    state.minimumSecond = minimumSecond;
    const float maximumFirst = std::max(minimumFirst,
        state.totalWidth - minimumSecond - kDividerWidth);
    state.firstWidth = std::clamp(state.totalWidth * state.ratio, minimumFirst,
        maximumFirst);
}

bool beginSplitPaneFirst(SplitPaneState& state, const char* childId,
                         ImGuiWindowFlags flags) {
    return ImGui::BeginChild(childId, ImVec2(state.firstWidth, state.height),
        ImGuiChildFlags_Borders, flags);
}

void endSplitPaneFirst() {
    ImGui::EndChild();
}

void splitPaneDivider(SplitPaneState& state, const char* id) {
    ImGui::SameLine(0.0f, 0.0f);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    ImGui::InvisibleButton("##divider", ImVec2(kDividerWidth, state.height));
    if (ImGui::IsItemActive()) {
        const float delta = ImGui::GetIO().MouseDelta.x;
        if (delta != 0.0f) {
            const float maximumFirst = std::max(state.minimumFirst,
                state.totalWidth - state.minimumSecond - kDividerWidth);
            state.firstWidth = std::clamp(state.firstWidth + delta, state.minimumFirst,
                maximumFirst);
            state.ratio = state.firstWidth / std::max(1.0f, state.totalWidth);
        }
    }
    const bool highlighted = ImGui::IsItemHovered() || ImGui::IsItemActive();
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(start.x + 2.0f, start.y),
        ImVec2(start.x + 5.0f, start.y + state.height),
        tokens::toU32(highlighted ? tokens::Gold500 : tokens::withAlpha(tokens::Jade500, 0.55f)),
        2.0f);
    ImGui::PopID();
}

bool beginSplitPaneSecond(SplitPaneState& state, const char* childId,
                          ImGuiWindowFlags flags) {
    ImGui::SameLine(0.0f, 0.0f);
    return ImGui::BeginChild(childId, ImVec2(0.0f, state.height), ImGuiChildFlags_Borders, flags);
}

void endSplitPaneSecond() {
    ImGui::EndChild();
}

} // namespace terra::ui
