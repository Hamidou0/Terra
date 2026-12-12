#pragma once

#include <imgui.h>

namespace terra::ui {

// Resizable horizontal two-pane region. One state per screen.
struct SplitPaneState {
    float ratio{0.5f};
    float totalWidth{0.0f};
    float firstWidth{0.0f};
    float height{0.0f};
    float minimumFirst{180.0f};
    float minimumSecond{220.0f};
};

// height <= 0 fills the remaining content height.
void beginSplitPane(SplitPaneState& state, float height = 0.0f,
                    float minimumFirst = 180.0f, float minimumSecond = 220.0f);

// Always pair begin/end, even when begin returns false.
bool beginSplitPaneFirst(SplitPaneState& state, const char* childId,
                         ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysVerticalScrollbar);
void endSplitPaneFirst();

void splitPaneDivider(SplitPaneState& state, const char* id = "##splitter");

bool beginSplitPaneSecond(SplitPaneState& state, const char* childId,
                          ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysVerticalScrollbar);
void endSplitPaneSecond();

} // namespace terra::ui
