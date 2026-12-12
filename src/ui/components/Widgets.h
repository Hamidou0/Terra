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
