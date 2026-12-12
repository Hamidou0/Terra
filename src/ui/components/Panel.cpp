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
    return ImGui::BeginChild("##panel", size, ImGuiChildFlags_Borders, flags);
}

void endPanel() {
    ImGui::EndChild();
    ImGui::PopID();
}

} // namespace terra::ui
