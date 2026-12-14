#pragma once

#include <imgui.h>

#include <string>
#include <string_view>

namespace terra::ui::visuals {

// Deterministic 0..1 hash for stable per-object variation (cells, buildings,
// NPCs). Never uses the simulation RNG, so presentation cannot perturb play.
float hash01(std::string_view text, unsigned salt = 0);

ImVec4 shade(const ImVec4& color, float factor);
ImU32 toU32(const ImVec4& color);
ImU32 withAlpha(const ImVec4& color, float alpha);

// Draws a texture into an arbitrary quad with per-corner UVs. Falls back to a
// filled quad when the texture is missing, so art stays optional.
void texturedQuad(ImDrawList* draw, ImTextureID texture, const ImVec2 quad[4],
                  const ImVec2 uv[4], ImU32 tint, ImU32 fallback);

// Animated flame used by forges, lanterns, and campfires. Time is real time so
// animation keeps running while the world clock is paused.
void flame(ImDrawList* draw, ImVec2 base, float height, float time, float phase,
           ImU32 outer, ImU32 mid, ImU32 core);

// Rising smoke puffs above a chimney.
void smoke(ImDrawList* draw, ImVec2 origin, float size, float time, float phase,
           ImU32 color);

// Layered-canopy tree with a trunk and ink outline.
void tree(ImDrawList* draw, ImVec2 base, float size, float time, float phase,
          ImU32 canopy, ImU32 canopyLight, ImU32 trunk, ImU32 outline);

// Small robed figure. facing is a signed x offset in [-1, 1]; bob is a vertical
// offset in pixels.
void figure(ImDrawList* draw, ImVec2 feet, float height, ImU32 robe, ImU32 trim,
            ImU32 skin, float facing, float bob, ImU32 outline);

// Procedural crop art inside a bed rectangle. Growth is 0..1; ready brightens
// the crop and adds a subtle spirit glow for spirit rice.
void crop(ImDrawList* draw, ImVec2 bedMin, ImVec2 bedMax, const std::string& cropId,
          float growth, bool ready, float time, float moisture01);

// Moving glints across a ground quad (water).
void waterShimmer(ImDrawList* draw, const ImVec2 quad[4], float time, float phase,
                  ImU32 glint);

// Hanging lantern with a flickering warm glow when lit.
void lantern(ImDrawList* draw, ImVec2 pos, float size, float time, float phase,
             bool lit);

} // namespace terra::ui::visuals
