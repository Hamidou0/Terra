#pragma once

namespace terra::app {
enum class AppScreen;
}

namespace terra::ui {

inline constexpr float GlobalHudHeight = 60.0f;

void applyTerraTheme();
void beginMainScreen(const char* name);
void beginScrollableContent(const char* childId, float height = 0.0f);
void endScrollableContent();
// Gold section heading with separator, used across screens for hierarchy.
void sectionHeading(const char* text);
// Consistent top navigation row; the current screen is highlighted/disabled.
void drawScreenNav(app::AppScreen& screen, app::AppScreen current);
// Rarity palette shared by inventory, shops and loot.
struct RarityColors { float r, g, b; };
RarityColors rarityColor(const char* rarity);

} // namespace terra::ui
