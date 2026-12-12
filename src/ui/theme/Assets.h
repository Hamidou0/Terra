#pragma once

#include <SDL3/SDL.h>
#include <imgui.h>

#include <string>
#include <unordered_map>

namespace terra::ui {

// Owns presentation textures loaded from assets/ui. Missing files are not an
// error: panels fall back to vector-drawn ornamentation.
class Assets {
public:
    Assets() = default;
    Assets(const Assets&) = delete;
    Assets& operator=(const Assets&) = delete;
    ~Assets();

    bool load(SDL_Renderer* renderer);
    void shutdown();

    ImTextureID texture(const char* name) const;

private:
    std::unordered_map<std::string, SDL_Texture*> textures_;
};

} // namespace terra::ui
