#include "Assets.h"

#include "AssetPaths.h"

#include <SDL3_image/SDL_image.h>

#include <filesystem>

namespace terra::ui {
namespace {

constexpr const char* kTextureNames[] = {
    "paper_grain.png",
    "ink_clouds.png",
    "seal_frame.png",
};

} // namespace

Assets::~Assets() {
    shutdown();
}

bool Assets::load(SDL_Renderer* renderer) {
    shutdown();
    if (renderer == nullptr) return false;

    const std::filesystem::path root = assetRoot() / "ui";
    for (const char* name : kTextureNames) {
        const std::filesystem::path path = root / name;
        std::error_code ignored;
        if (!std::filesystem::exists(path, ignored)) continue;
        SDL_Texture* texture = IMG_LoadTexture(renderer, path.string().c_str());
        if (texture != nullptr) textures_.emplace(name, texture);
    }
    return true;
}

void Assets::shutdown() {
    for (auto& [name, texture] : textures_) {
        (void)name;
        if (texture != nullptr) SDL_DestroyTexture(texture);
    }
    textures_.clear();
}

ImTextureID Assets::texture(const char* name) const {
    if (name == nullptr) return 0;
    const auto found = textures_.find(name);
    if (found == textures_.end() || found->second == nullptr) return 0;
    return static_cast<ImTextureID>(reinterpret_cast<intptr_t>(found->second));
}

} // namespace terra::ui
