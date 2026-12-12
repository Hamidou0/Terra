#include "Modal.h"

namespace terra::ui {

bool beginModal(const char* id, bool& open, const ImVec2& size) {
    if (!open) return false;
    if (!ImGui::IsPopupOpen(id)) ImGui::OpenPopup(id);
    if (size.x > 0.0f || size.y > 0.0f)
        ImGui::SetNextWindowSize(size, ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(id)) {
        open = false;
        return false;
    }
    return true;
}

void endModal() {
    ImGui::EndPopup();
}

} // namespace terra::ui
