#pragma once

#include <imgui.h>

namespace terra::ui {

// Opens a bordered content region with an optional section header. Always pair
// with endPanel(), even when beginPanel() returns false.
bool beginPanel(const char* id, const char* title = nullptr,
                ImVec2 size = ImVec2(0.0f, 0.0f), bool scroll = false);
void endPanel();

} // namespace terra::ui
