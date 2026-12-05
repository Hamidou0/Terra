#pragma once

namespace terra::ui {

void applyTerraTheme();
void beginMainScreen(const char* name);
void beginScrollableContent(const char* childId);
void endScrollableContent();

} // namespace terra::ui
