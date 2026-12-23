#pragma once

#include "app/GameSession.h"

#include <string>

namespace terra::ui {

struct RecipePanelState {
    char search[64]{};
    int filter{0}; // 0 all, 1 craftable now, 2 missing ingredients
    int station{0}; // 0 all, 1 campfire, 2 kitchen, 3 any-station
    bool showCrafting{true};
};

// Shared searchable recipe/cooking panel for the Crafting screen and world
// cooking spots. Uses IngredientPool's deterministic planner so the preview
// and the consumed items agree exactly.
void drawRecipePanel(app::GameSession& session, RecipePanelState& state,
                     const std::string& idSuffix = "");

} // namespace terra::ui
