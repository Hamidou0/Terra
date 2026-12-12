#pragma once

#include <filesystem>
#include <string>

namespace terra::ui {

// Resolves the presentation asset root. Prefers the configured source-tree
// path; falls back to an `assets` directory beside the working directory so a
// packaged build still works.
inline std::filesystem::path assetRoot() {
#ifdef TERRA_ASSET_DIR
    const std::filesystem::path configured(TERRA_ASSET_DIR);
    std::error_code ignored;
    if (std::filesystem::exists(configured, ignored)) return configured;
#endif
    return std::filesystem::path("assets");
}

} // namespace terra::ui
