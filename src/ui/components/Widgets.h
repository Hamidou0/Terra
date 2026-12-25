#pragma once

#include "theme/Tokens.h"

#include <imgui.h>

namespace terra::ui {

enum class Icon {
    Character,
    Inventory,
    Cultivation,
    Crafting,
    World,
    Settings,
    Save,
    Menu,
    Clock,
    Gold,
    Stone,
    Weight,
    Heart,
    Compass,
    Map,
};

enum class ActionVariant {
    Primary,
    Secondary,
    Danger,
};

// Vector icon drawn on an ImDrawList. Keeps the rail and stat pills readable
// without requiring an icon font asset.
void drawIcon(ImDrawList* draw, Icon icon, ImVec2 center, float size, ImU32 color);

// Soft ink-wash backdrop with a faint moon and mountain silhouettes.
void inkBackdrop(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum);

// Restrained corner scrollwork for panel frames.
void ornamentCorners(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum, ImU32 color);

void sectionHeader(const char* text);

// Screen title block: large serif title, optional subtitle, and a thin rule.
void pageHeader(const char* title, const char* subtitle = nullptr);

// Effective text scale (1.0 at the base font size), for scaling fixed widths.
float uiScale();

// Compact quantity control: a writable field with -/+ steps, a visible
// "value / maximum" readout, and optional 1 / Half / All shortcuts. The value
// is clamped to [1, maximum]. Returns true when the user changed it.
bool amountInput(const char* id, int& amount, int maximum, bool quickButtons = true,
                 float width = -1.0f);

void statBar(const char* label, double current, double maximum,
             const char* text = nullptr, const ImVec4& color = tokens::Jade500);

bool actionButton(const char* label, ActionVariant variant = ActionVariant::Secondary,
                  ImVec2 size = ImVec2(0.0f, 0.0f), bool enabled = true,
                  const char* disabledReason = nullptr);

void sealBadge(const char* text);
void emptyState(const char* message);
void muted(const char* text);

// Call immediately after EndDisabled(): shows the reason when the disabled
// item is hovered.
void disabledTooltip(const char* reason);

// Shared D-S potential grade color.
ImVec4 gradeColor(const char* grade);

} // namespace terra::ui

// Global button wrapping: a button that would spill past the panel edge moves
// to the next line instead. The macros route every existing ImGui::Button and
// ImGui::SmallButton call site through the wrapping helpers, so all buttons
// share the behaviour without touching each call.
namespace ImGui {
bool TerraWrappedButton(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f));
bool TerraWrappedSmallButton(const char* label);
} // namespace ImGui
#define Button(...) TerraWrappedButton(__VA_ARGS__)
#define SmallButton(...) TerraWrappedSmallButton(__VA_ARGS__)
