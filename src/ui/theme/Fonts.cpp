#include "Fonts.h"

#include "AssetPaths.h"
#include "Tokens.h"

#include <filesystem>
#include <string>

namespace terra::ui::fonts {
namespace {

std::string pathString(const std::filesystem::path& path) {
    return path.lexically_normal().string();
}

bool fileExists(const std::filesystem::path& path) {
    std::error_code ignored;
    return std::filesystem::exists(path, ignored);
}

} // namespace

bool load(FontSet& fonts, float scale) {
    const float clampedScale = scale <= 0.0f ? 1.0f : scale;
    const std::filesystem::path root = assetRoot() / "fonts";
    const std::filesystem::path bodyPath = root / "SourceSans3-Regular.ttf";
    if (!fileExists(bodyPath)) return false;

    ImGuiIO& io = ImGui::GetIO();
    fonts.body = io.Fonts->AddFontFromFileTTF(pathString(bodyPath).c_str(),
        tokens::FontBody * clampedScale);
    if (fonts.body == nullptr) return false;

    const auto add = [clampedScale](const std::filesystem::path& path, float size) -> ImFont* {
        if (!fileExists(path)) return nullptr;
        return ImGui::GetIO().Fonts->AddFontFromFileTTF(pathString(path).c_str(),
            size * clampedScale);
    };

    const std::filesystem::path semibold = root / "SourceSans3-Semibold.ttf";
    fonts.bodySmall = add(semibold, tokens::FontBodySmall);
    fonts.heading = add(root / "CormorantGaramond-SemiBold.ttf", tokens::FontHeading);
    fonts.title = add(root / "CormorantGaramond-SemiBold.ttf", tokens::FontTitle);

    const std::filesystem::path iconPath = root / "fa-solid-900.ttf";
    if (fileExists(iconPath)) {
        ImFontConfig config;
        config.MergeMode = true;
        config.PixelSnapH = true;
        fonts.icons = io.Fonts->AddFontFromFileTTF(pathString(iconPath).c_str(),
            tokens::FontIcon * clampedScale, &config);
    }

    io.FontDefault = fonts.body;
    return true;
}

void unload() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->ClearFonts();
    io.FontDefault = nullptr;
}

} // namespace terra::ui::fonts
