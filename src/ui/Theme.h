#pragma once

#include <string>

namespace terra::app {
enum class AppScreen;
}

namespace terra::ui {

// Deprecated: the shell owns the top bar now. Kept at zero for old call sites.
inline constexpr float GlobalHudHeight = 0.0f;

void applyTerraTheme();

// Content inset set by the shell every frame (left rail width, top bar height).
// Screens position themselves inside this region.
void setContentInset(float left, float top);
float contentInsetLeft();
float contentInsetTop();

void beginMainScreen(const char* name);
void beginScrollableContent(const char* childId, float height = 0.0f);
void endScrollableContent();
// Gold section heading with separator, used across screens for hierarchy.
void sectionHeading(const char* text);
// Legacy navigation row. The shell's left rail owns navigation now, so this
// intentionally draws nothing; Save/Load and other page actions stay with the
// calling screen.
void drawScreenNav(app::AppScreen& screen, app::AppScreen current);
// Human duration: "10m", "1h 20m", "2h".
std::string formatDuration(double hours);
// Rarity palette shared by inventory, shops and loot.
struct RarityColors { float r, g, b; };
RarityColors rarityColor(const char* rarity);

} // namespace terra::ui
