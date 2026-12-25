#include "Widgets.h"

#include "theme/Fonts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

// The wrapping macros are for call sites; the implementations below need the
// real ImGui functions.
#undef Button
#undef SmallButton

namespace ImGui {
namespace {
// If the next button would not fit beside the previous item, drop to the next
// line before drawing it.
void terraWrapButtonIfNeeded(float width) {
    const ImGuiStyle& style = GetStyle();
    const float startX = GetWindowContentRegionMin().x;
    const ImVec2 cursor = GetCursorPos();
    if (cursor.x <= startX + 0.5f) return;
    if (GetContentRegionAvail().x >= width + style.ItemSpacing.x) return;
    const float nextY = GetItemRectMax().y - GetWindowPos().y + style.ItemSpacing.y;
    SetCursorPos(ImVec2(startX, nextY));
}
} // namespace

bool TerraWrappedButton(const char* label, const ImVec2& size) {
    const ImGuiStyle& style = GetStyle();
    const float width = size.x > 0.0f ? size.x
        : CalcTextSize(label, nullptr, true).x + style.FramePadding.x * 2.0f;
    terraWrapButtonIfNeeded(width);
    return Button(label, size);
}

bool TerraWrappedSmallButton(const char* label) {
    const ImGuiStyle& style = GetStyle();
    terraWrapButtonIfNeeded(
        CalcTextSize(label, nullptr, true).x + style.FramePadding.x * 2.0f);
    return SmallButton(label);
}
} // namespace ImGui

namespace terra::ui {
namespace {

ImU32 u32(const ImVec4& color) {
    return tokens::toU32(color);
}

ImVec2 offset(ImVec2 center, float x, float y, float size) {
    return ImVec2(center.x + x * size, center.y + y * size);
}

} // namespace

void drawIcon(ImDrawList* draw, Icon icon, ImVec2 center, float size, ImU32 color) {
    const float s = size;
    switch (icon) {
        case Icon::Character:
            draw->AddCircleFilled(offset(center, 0.0f, -0.24f, s), s * 0.17f, color);
            draw->AddRectFilled(offset(center, -0.27f, 0.04f, s), offset(center, 0.27f, 0.34f, s),
                color, s * 0.22f);
            break;
        case Icon::Inventory:
            draw->AddRect(offset(center, -0.30f, -0.08f, s), offset(center, 0.30f, 0.34f, s),
                color, s * 0.08f, 0, 1.6f);
            draw->AddCircle(offset(center, 0.0f, -0.10f, s), s * 0.16f, color, 12, 1.6f);
            break;
        case Icon::Cultivation:
            draw->AddCircle(center, s * 0.30f, color, 20, 1.6f);
            draw->AddCircleFilled(center, s * 0.10f, color);
            for (int i = 0; i < 4; ++i) {
                const float angle = static_cast<float>(i) * 1.5707963f;
                draw->AddLine(offset(center, std::cos(angle) * 0.34f, std::sin(angle) * 0.34f, s),
                    offset(center, std::cos(angle) * 0.44f, std::sin(angle) * 0.44f, s), color, 1.4f);
            }
            break;
        case Icon::Crafting:
            draw->AddLine(offset(center, -0.22f, 0.30f, s), offset(center, 0.08f, -0.04f, s),
                color, 3.0f);
            draw->AddRectFilled(offset(center, 0.02f, -0.30f, s), offset(center, 0.30f, -0.08f, s),
                color, s * 0.04f);
            break;
        case Icon::World:
            draw->AddCircle(center, s * 0.30f, color, 24, 1.6f);
            draw->AddLine(offset(center, -0.30f, 0.0f, s), offset(center, 0.30f, 0.0f, s), color, 1.4f);
            draw->AddLine(offset(center, 0.0f, -0.30f, s), offset(center, 0.0f, 0.30f, s), color, 1.4f);
            break;
        case Icon::Settings:
            draw->AddCircle(center, s * 0.17f, color, 16, 1.6f);
            for (int i = 0; i < 8; ++i) {
                const float angle = static_cast<float>(i) * 0.7853982f;
                draw->AddLine(offset(center, std::cos(angle) * 0.22f, std::sin(angle) * 0.22f, s),
                    offset(center, std::cos(angle) * 0.32f, std::sin(angle) * 0.32f, s), color, 1.6f);
            }
            break;
        case Icon::Save:
            draw->AddRect(offset(center, -0.28f, -0.28f, s), offset(center, 0.28f, 0.28f, s),
                color, s * 0.04f, 0, 1.6f);
            draw->AddRectFilled(offset(center, -0.12f, -0.28f, s), offset(center, 0.12f, -0.08f, s),
                color);
            draw->AddRect(offset(center, -0.16f, 0.08f, s), offset(center, 0.16f, 0.28f, s),
                color, 0.0f, 0, 1.2f);
            break;
        case Icon::Menu:
            for (int i = 0; i < 3; ++i) {
                const float y = -0.18f + static_cast<float>(i) * 0.18f;
                draw->AddLine(offset(center, -0.28f, y, s), offset(center, 0.28f, y, s), color, 1.6f);
            }
            break;
        case Icon::Clock:
            draw->AddCircle(center, s * 0.30f, color, 20, 1.6f);
            draw->AddLine(center, offset(center, 0.0f, -0.20f, s), color, 1.6f);
            draw->AddLine(center, offset(center, 0.16f, 0.06f, s), color, 1.6f);
            break;
        case Icon::Gold:
            draw->AddCircle(center, s * 0.28f, color, 20, 1.6f);
            draw->AddCircle(center, s * 0.14f, color, 16, 1.2f);
            break;
        case Icon::Stone:
            draw->AddQuadFilled(offset(center, 0.0f, -0.28f, s), offset(center, 0.22f, 0.0f, s),
                offset(center, 0.0f, 0.28f, s), offset(center, -0.22f, 0.0f, s), color);
            break;
        case Icon::Weight:
            draw->AddTriangleFilled(offset(center, -0.26f, 0.20f, s), offset(center, 0.26f, 0.20f, s),
                offset(center, 0.0f, -0.20f, s), color);
            break;
        case Icon::Heart:
            draw->AddCircleFilled(offset(center, -0.12f, -0.08f, s), s * 0.16f, color);
            draw->AddCircleFilled(offset(center, 0.12f, -0.08f, s), s * 0.16f, color);
            draw->AddTriangleFilled(offset(center, -0.27f, -0.04f, s), offset(center, 0.27f, -0.04f, s),
                offset(center, 0.0f, 0.28f, s), color);
            break;
        case Icon::Compass:
            draw->AddCircle(center, s * 0.30f, color, 20, 1.6f);
            draw->AddTriangleFilled(offset(center, 0.0f, -0.20f, s), offset(center, 0.10f, 0.06f, s),
                offset(center, -0.10f, 0.06f, s), color);
            break;
        case Icon::Map:
            draw->AddLine(offset(center, -0.28f, -0.18f, s), offset(center, -0.10f, -0.26f, s),
                color, 1.6f);
            draw->AddLine(offset(center, -0.10f, -0.26f, s), offset(center, 0.10f, -0.16f, s),
                color, 1.6f);
            draw->AddLine(offset(center, 0.10f, -0.16f, s), offset(center, 0.28f, -0.24f, s),
                color, 1.6f);
            draw->AddLine(offset(center, -0.28f, -0.18f, s), offset(center, -0.28f, 0.20f, s),
                color, 1.6f);
            draw->AddLine(offset(center, -0.10f, -0.26f, s), offset(center, -0.10f, 0.14f, s),
                color, 1.6f);
            draw->AddLine(offset(center, 0.10f, -0.16f, s), offset(center, 0.10f, 0.24f, s),
                color, 1.6f);
            draw->AddLine(offset(center, 0.28f, -0.24f, s), offset(center, 0.28f, 0.16f, s),
                color, 1.6f);
            draw->AddLine(offset(center, -0.28f, 0.20f, s), offset(center, -0.10f, 0.14f, s),
                color, 1.6f);
            draw->AddLine(offset(center, -0.10f, 0.14f, s), offset(center, 0.10f, 0.24f, s),
                color, 1.6f);
            draw->AddLine(offset(center, 0.10f, 0.24f, s), offset(center, 0.28f, 0.16f, s),
                color, 1.6f);
            break;
    }
}

void inkBackdrop(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum) {
    if (draw == nullptr) return;
    draw->AddRectFilledMultiColor(minimum, maximum, u32(tokens::Ink900), u32(tokens::Ink900),
        u32(tokens::Ink800), u32(tokens::Ink800));

    const float width = maximum.x - minimum.x;
    const float height = maximum.y - minimum.y;
    if (width <= 1.0f || height <= 1.0f) return;

    draw->AddCircleFilled(ImVec2(maximum.x - width * 0.12f, minimum.y + height * 0.12f),
        std::min(width, height) * 0.09f, u32(tokens::withAlpha(tokens::Gold300, 0.035f)));

    for (int layer = 0; layer < 3; ++layer) {
        const float baseY = maximum.y - height * 0.02f - static_cast<float>(layer) * height * 0.045f;
        const ImU32 color = u32(tokens::withAlpha(tokens::Jade500, 0.05f - 0.012f * layer));
        const float peak = height * (0.10f + 0.04f * layer);
        draw->AddTriangleFilled(ImVec2(minimum.x - width * 0.05f, baseY),
            ImVec2(minimum.x + width * 0.22f, baseY - peak),
            ImVec2(minimum.x + width * 0.46f, baseY), color);
        draw->AddTriangleFilled(ImVec2(minimum.x + width * 0.28f, baseY),
            ImVec2(minimum.x + width * 0.55f, baseY - peak * 1.15f),
            ImVec2(minimum.x + width * 0.82f, baseY), color);
        draw->AddTriangleFilled(ImVec2(minimum.x + width * 0.66f, baseY),
            ImVec2(minimum.x + width * 0.88f, baseY - peak * 0.85f),
            ImVec2(maximum.x + width * 0.05f, baseY), color);
    }
}

void ornamentCorners(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum, ImU32 color) {
    if (draw == nullptr) return;
    const float inset = 4.0f;
    const float length = 14.0f;
    const auto corner = [&](ImVec2 point, float sx, float sy) {
        const ImVec2 anchor(point.x + sx * inset, point.y + sy * inset);
        draw->AddLine(anchor, ImVec2(anchor.x + sx * length, anchor.y), color, 1.0f);
        draw->AddLine(anchor, ImVec2(anchor.x, anchor.y + sy * length), color, 1.0f);
        draw->AddCircleFilled(anchor, 1.4f, color);
    };
    corner(minimum, 1.0f, 1.0f);
    corner(ImVec2(maximum.x, minimum.y), -1.0f, 1.0f);
    corner(maximum, -1.0f, -1.0f);
    corner(ImVec2(minimum.x, maximum.y), 1.0f, -1.0f);
}

float uiScale() {
    const float base = ImGui::GetStyle().FontSizeBase;
    return base > 0.0f ? ImGui::GetFontSize() / base : 1.0f;
}

bool amountInput(const char* id, int& amount, int maximum, bool quickButtons, float width) {
    maximum = std::max(1, maximum);
    amount = std::clamp(amount, 1, maximum);
    bool changed = false;
    ImGui::PushID(id);
    const float inputWidth = width > 0.0f
        ? width * uiScale()
        : std::max(100.0f, 84.0f * uiScale());
    ImGui::SetNextItemWidth(inputWidth);
    if (ImGui::InputInt("##amount", &amount, 1, 10)) changed = true;
    amount = std::clamp(amount, 1, maximum);
    ImGui::SameLine();
    ImGui::TextDisabled("/ %d", maximum);
    if (quickButtons) {
        const std::pair<const char*, int> shortcuts[] = {
            {"1", 1}, {"Half", std::max(1, maximum / 2)}, {"All", maximum}};
        for (const auto& [label, value] : shortcuts) {
            ImGui::SameLine();
            if (ImGui::SmallButton(label)) {
                amount = value;
                changed = true;
            }
        }
    }
    ImGui::PopID();
    return changed;
}

void pageHeader(const char* title, const char* subtitle) {
    if (title == nullptr) return;
    ImGui::PushFont(fonts::loaded().title, ImGui::GetStyle().FontSizeBase * 1.55f);
    ImGui::TextColored(tokens::Gold500, "%s", title);
    ImGui::PopFont();
    if (subtitle != nullptr && subtitle[0] != '\0') {
        ImGui::TextDisabled("%s", subtitle);
    }
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    ImGui::GetWindowDrawList()->AddLine(start, ImVec2(start.x + width, start.y),
        tokens::toU32(tokens::withAlpha(tokens::Jade500, 0.45f)), 1.0f);
    ImGui::Dummy(ImVec2(0.0f, 2.0f));
}

void sectionHeader(const char* text) {
    if (text == nullptr) return;
    const float width = ImGui::GetContentRegionAvail().x;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImGui::PushFont(fonts::loaded().heading, 0.0f);
    ImGui::TextColored(tokens::Gold500, "%s", text);
    ImGui::PopFont();
    const ImVec2 textSize = ImGui::CalcTextSize(text);
    const float y = start.y + textSize.y * 0.5f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float lineEnd = start.x + std::max(textSize.x + 24.0f, width * 0.42f);
    draw->AddLine(ImVec2(start.x + textSize.x + 8.0f, y), ImVec2(lineEnd, y),
        u32(tokens::withAlpha(tokens::Jade500, 0.55f)), 1.0f);
    draw->AddRectFilled(ImVec2(lineEnd + 3.0f, y - 3.0f), ImVec2(lineEnd + 9.0f, y + 3.0f),
        u32(tokens::withAlpha(tokens::Gold500, 0.65f)));
    ImGui::Dummy(ImVec2(0.0f, 2.0f));
}

void statBar(const char* label, double current, double maximum, const char* text,
             const ImVec4& color) {
    const float fraction = maximum > 0.0
        ? static_cast<float>(std::clamp(current / maximum, 0.0, 1.0)) : 0.0f;
    char overlay[96];
    if (text != nullptr) {
        std::snprintf(overlay, sizeof(overlay), "%s", text);
    } else {
        std::snprintf(overlay, sizeof(overlay), "%.1f / %.1f", current, maximum);
    }
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", overlay);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
    ImGui::ProgressBar(fraction, ImVec2(-1.0f, 9.0f), "");
    ImGui::PopStyleColor();
}

bool actionButton(const char* label, ActionVariant variant, ImVec2 size, bool enabled,
                  const char* disabledReason) {
    ImVec4 background = tokens::Ink700;
    ImVec4 hovered = tokens::withAlpha(tokens::Jade500, 0.85f);
    ImVec4 active = tokens::Gold700;
    if (variant == ActionVariant::Primary) {
        background = tokens::Gold700;
        hovered = tokens::Gold500;
        active = tokens::Gold300;
    } else if (variant == ActionVariant::Danger) {
        background = tokens::withAlpha(tokens::Cinnabar, 0.85f);
        hovered = tokens::Cinnabar;
        active = tokens::withAlpha(tokens::Cinnabar, 0.70f);
    }
    ImGui::PushStyleColor(ImGuiCol_Button, background);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, active);
    if (!enabled) ImGui::BeginDisabled(true);
    const bool pressed = ImGui::TerraWrappedButton(label, size);
    if (!enabled) {
        ImGui::EndDisabled();
        if (disabledReason != nullptr &&
            ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", disabledReason);
        }
    }
    ImGui::PopStyleColor(3);
    return pressed;
}

void sealBadge(const char* text) {
    if (text == nullptr) return;
    const ImVec2 textSize = ImGui::CalcTextSize(text);
    const ImVec2 size(textSize.x + 12.0f, textSize.y + 6.0f);
    const ImVec2 position = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(position, ImVec2(position.x + size.x, position.y + size.y),
        u32(tokens::withAlpha(tokens::Cinnabar, 0.18f)), 2.0f);
    draw->AddRect(position, ImVec2(position.x + size.x, position.y + size.y),
        u32(tokens::withAlpha(tokens::Cinnabar, 0.80f)), 2.0f);
    draw->AddText(ImVec2(position.x + 6.0f, position.y + 3.0f), u32(tokens::Paper100), text);
    ImGui::Dummy(size);
}

void emptyState(const char* message) {
    ImGui::Dummy(ImVec2(0.0f, 8.0f));
    ImGui::TextDisabled("%s", message == nullptr ? "" : message);
    ImGui::Dummy(ImVec2(0.0f, 8.0f));
}

void muted(const char* text) {
    ImGui::TextDisabled("%s", text == nullptr ? "" : text);
}

void disabledTooltip(const char* reason) {
    if (reason == nullptr || reason[0] == '\0') return;
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", reason);
}

ImVec4 gradeColor(const char* grade) {
    if (grade == nullptr || grade[0] == '\0') return tokens::GradeD;
    switch (grade[0]) {
        case 'S': return tokens::GradeS;
        case 'A': return tokens::GradeA;
        case 'B': return tokens::GradeB;
        case 'C': return tokens::GradeC;
        case 'D': return tokens::GradeD;
        default: return tokens::Paper300;
    }
}

} // namespace terra::ui
