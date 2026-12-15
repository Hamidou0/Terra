#include "Assets.h"

#include "AssetPaths.h"

#include <SDL3_image/SDL_image.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace terra::ui {
namespace {

// Textures that predate the manifest keep loading by fixed name so existing
// saves of the UI keep working with no asset directory changes.
constexpr const char* kLegacyTextures[] = {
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
    for (const char* name : kLegacyTextures) {
        const std::filesystem::path path = root / name;
        std::error_code ignored;
        if (!std::filesystem::exists(path, ignored)) continue;
        SDL_Texture* texture = IMG_LoadTexture(renderer, path.string().c_str());
        if (texture != nullptr) {
            textures_.emplace(name, texture);
            entries_.emplace(name, Entry{name});
        } else {
            std::printf("[assets] failed to load %s: %s\n",
                path.string().c_str(), SDL_GetError());
        }
    }

    loadManifest(renderer);
    std::printf("[assets] loaded %zu textures from %s\n", textures_.size(),
        (assetRoot() / "ui").string().c_str());
    return true;
}

void Assets::loadManifest(SDL_Renderer* renderer) {
    // Manifest entries are loaded on top of the legacy list; a malformed file
    // is ignored rather than failing startup.
    const std::filesystem::path manifestPath = assetRoot() / "ui" / "visuals.json";
    std::error_code ignored;
    if (!std::filesystem::exists(manifestPath, ignored)) return;
    std::ifstream stream(manifestPath);
    if (!stream) return;
    nlohmann::json json;
    try {
        stream >> json;
    } catch (const std::exception&) {
        return;
    }
    if (!json.is_object()) return;
    const auto textures = json.find("textures");
    if (textures == json.end() || !textures->is_array()) return;

    for (const auto& item : *textures) {
        if (!item.is_object()) continue;
        const std::string name = item.value("name", std::string{});
        const std::string file = item.value("file", std::string{});
        if (name.empty() || file.empty()) continue;
        Entry entry;
        entry.file = file;
        entry.columns = std::max(1, item.value("columns", 1));
        entry.rows = std::max(1, item.value("rows", 1));
        entry.frames = std::max(1, item.value("frames", entry.columns * entry.rows));
        entry.fps = std::max(0.0f, item.value("fps", 0.0f));
        entry.diamond = item.value("diamond", false);
        entry.nearest = item.value("nearest", false);
        entries_[name] = entry;

        if (textures_.count(name) != 0) continue;
        const std::filesystem::path path = assetRoot() / "ui" / file;
        if (!std::filesystem::exists(path, ignored)) continue;
        if (renderer == nullptr) continue;
        if (SDL_Texture* texture = IMG_LoadTexture(renderer, path.string().c_str());
            texture != nullptr) {
            if (entry.nearest)
                SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
            textures_.emplace(name, texture);
        } else {
            std::printf("[assets] failed to load %s (%s): %s\n", name,
                path.string().c_str(), SDL_GetError());
        }
    }
}

void Assets::shutdown() {
    for (auto& [name, texture] : textures_) {
        (void)name;
        if (texture != nullptr) SDL_DestroyTexture(texture);
    }
    textures_.clear();
    entries_.clear();
}

bool Assets::has(const char* name) const {
    return name != nullptr && texture(name) != 0;
}

ImTextureID Assets::texture(const char* name) const {
    if (name == nullptr) return 0;
    const auto found = textures_.find(name);
    if (found == textures_.end() || found->second == nullptr) return 0;
    return static_cast<ImTextureID>(reinterpret_cast<intptr_t>(found->second));
}

std::size_t Assets::textureCount() const { return textures_.size(); }

bool Assets::diamond(const char* name) const {
    if (name == nullptr) return false;
    const auto found = entries_.find(name);
    return found != entries_.end() && found->second.diamond;
}

VisualFrame Assets::frame(const char* name, int index, float timeSeconds) const {
    VisualFrame result;
    result.texture = texture(name);
    if (name == nullptr) return result;
    const auto found = entries_.find(name);
    if (found == entries_.end()) return result;
    const Entry& entry = found->second;
    int frame = std::clamp(index, 0, entry.frames - 1);
    if (entry.fps > 0.0f && entry.frames > 1) {
        const int stepped = static_cast<int>(timeSeconds * entry.fps);
        frame = ((stepped % entry.frames) + entry.frames) % entry.frames;
    }
    const int column = frame % entry.columns;
    const int row = (frame / entry.columns) % entry.rows;
    result.uv0 = ImVec2(static_cast<float>(column) / static_cast<float>(entry.columns),
        static_cast<float>(row) / static_cast<float>(entry.rows));
    result.uv1 = ImVec2(static_cast<float>(column + 1) / static_cast<float>(entry.columns),
        static_cast<float>(row + 1) / static_cast<float>(entry.rows));
    return result;
}

} // namespace terra::ui
