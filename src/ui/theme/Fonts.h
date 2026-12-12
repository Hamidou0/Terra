#pragma once

#include <imgui.h>

namespace terra::ui::fonts {

struct FontSet {
    ImFont* body{nullptr};
    ImFont* bodySmall{nullptr};
    ImFont* heading{nullptr};
    ImFont* title{nullptr};
    ImFont* icons{nullptr};
};

// Loads the OFL font set from assets/fonts at the given text scale. Returns
// false and leaves ImGui's default font in place when the files are absent.
bool load(FontSet& fonts, float scale);

// Clears the atlas so load() can rebuild it after a text-scale change.
void unload();

} // namespace terra::ui::fonts
