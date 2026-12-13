#pragma once

#include "TownProjection.h"
#include "app/GameSession.h"
#include "systems/TownMapEngine.h"

#include <string>
#include <vector>

namespace terra::ui {

// Walkable town map with a shared camera for the flat and isometric views.
// All simulation reads go through GameSession; all geometry goes through
// TownProjection, so the two renderers cannot disagree about a cell.
class TownMapPanel {
public:
    void draw(app::GameSession& session, const registry::TownDefinition& town,
              float width, float height, std::string& selectedBuildingId);

private:
    TownViewMode view_{TownViewMode::Isometric};
    float zoom_{1.0f};
    float panX_{0.0f};
    float panY_{0.0f};
    bool follow_{true};
    bool fitPending_{true};
    bool centerPending_{false};
    bool userAdjusted_{false};
    std::string townId_;
    float lastCanvasWidth_{-1.0f};
    float lastCanvasHeight_{-1.0f};
    std::vector<systems::GridPoint> hoverPath_;
    int pathFromX_{-1};
    int pathFromY_{-1};
    int pathToX_{-1};
    int pathToY_{-1};
    double lastKeyStepTime_{-10.0};
};

} // namespace terra::ui
