#pragma once

#include "core/GameState.h"

#include <string>

namespace terra::systems {

class SaveManager {
public:
    // Bump when persisted fields require an explicit transformation. Older
    // files are walked through the migration chain before parsing.
    static constexpr int SchemaVersion = 18;

    static bool save(const core::GameState& state, const std::string& path, std::string& error);
    static bool load(core::GameState& state, const std::string& path, std::string& error);
    static bool exists(const std::string& path);
};

} // namespace terra::systems
