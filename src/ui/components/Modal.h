#pragma once

#include <imgui.h>

namespace terra::ui {

// Opens (if needed) and begins a modal popup. Pair with endModal().
// Sets `open` to false when the popup has been dismissed.
bool beginModal(const char* id, bool& open, const ImVec2& size = ImVec2(0.0f, 0.0f));
void endModal();

} // namespace terra::ui
