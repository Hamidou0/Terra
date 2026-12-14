#pragma once

#include "TownProjection.h"
#include "app/GameSession.h"
#include "systems/TownMapEngine.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::ui {

class Assets;

// Walkable town map with a shared camera for the flat and isometric views.
// All simulation reads go through GameSession; all geometry goes through
// TownProjection, so the two renderers cannot disagree about a cell.
class TownMapPanel {
public:
    void draw(app::GameSession& session, const registry::TownDefinition& town,
              float width, float height, std::string& selectedBuildingId,
              const Assets* assets = nullptr);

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
    struct NpcTween {
        float fromX{0.0f};
        float fromY{0.0f};
        float toX{0.0f};
        float toY{0.0f};
        double started{0.0};
    };
    std::unordered_map<std::string, NpcTween> npcTweens_;
    int pathFromX_{-1};
    int pathFromY_{-1};
    int pathToX_{-1};
    int pathToY_{-1};
    double lastKeyStepTime_{-10.0};
};

} // namespace terra::ui
