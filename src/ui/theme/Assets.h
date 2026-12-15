#pragma once

#include <SDL3/SDL.h>
#include <imgui.h>

#include <string>
#include <unordered_map>

namespace terra::ui {

// One frame of a texture (or texture atlas cell), with UV coordinates ready for
// ImGui draw calls.
struct VisualFrame {
    ImTextureID texture{0};
    ImVec2 uv0{0.0f, 0.0f};
    ImVec2 uv1{1.0f, 1.0f};
};

// Owns presentation textures loaded from assets/ui. Textures are described by
// assets/ui/visuals.json (optionally as frame atlases) and the legacy fixed
// list. Missing files are not an error: panels fall back to vector drawing.
class Assets {
public:
    Assets() = default;
    Assets(const Assets&) = delete;
    Assets& operator=(const Assets&) = delete;
    ~Assets();

    bool load(SDL_Renderer* renderer);
    void shutdown();

    bool has(const char* name) const;
    ImTextureID texture(const char* name) const;
    std::size_t textureCount() const;
    // True for pixel-art diamond ground tiles: draw with diamond UVs
    // (edge-midpoint corners) instead of full-rectangle UVs.
    bool diamond(const char* name) const;

    // Resolves one frame by index. When the entry declares an fps and more than
    // one frame, timeSeconds selects the frame cyclically.
    VisualFrame frame(const char* name, int index, float timeSeconds) const;

private:
    struct Entry {
        std::string file;
        int columns{1};
        int rows{1};
        int frames{1};
        float fps{0.0f};
        bool diamond{false};
        bool nearest{false};
    };

    void loadManifest(SDL_Renderer* renderer);

    std::unordered_map<std::string, SDL_Texture*> textures_;
    std::unordered_map<std::string, Entry> entries_;
};

} // namespace terra::ui
