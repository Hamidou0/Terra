#include "Panel.h"

#include "Widgets.h"

namespace terra::ui {

bool beginPanel(const char* id, const char* title, ImVec2 size, bool scroll) {
    ImGui::PushID(id);
    if (title != nullptr && title[0] != '\0') {
        sectionHeader(title);
    }
    const ImGuiWindowFlags flags = scroll ? ImGuiWindowFlags_AlwaysVerticalScrollbar
                                         : ImGuiWindowFlags_None;
    const bool open = ImGui::BeginChild("##panel", size, ImGuiChildFlags_Borders, flags);
    if (open) {
        const ImVec2 position = ImGui::GetWindowPos();
        const ImVec2 extent = ImGui::GetWindowSize();
        ornamentCorners(ImGui::GetWindowDrawList(), position,
            ImVec2(position.x + extent.x, position.y + extent.y),
            tokens::toU32(tokens::withAlpha(tokens::Gold500, 0.30f)));
    }
    return open;
}

void endPanel() {
    ImGui::EndChild();
    ImGui::PopID();
}

} // namespace terra::ui
