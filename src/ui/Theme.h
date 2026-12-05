#pragma once

namespace terra::ui {

inline constexpr float GlobalHudHeight = 44.0f;

void applyTerraTheme();
void beginMainScreen(const char* name);
void beginScrollableContent(const char* childId);
void endScrollableContent();

} // namespace terra::ui
