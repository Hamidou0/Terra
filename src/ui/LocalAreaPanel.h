#pragma once

#include "TownProjection.h"
#include "app/GameSession.h"

#include <string>

namespace terra::ui {

class Assets;

// Generated local wilderness for one regional cell. Shows the walkable
// surface, cave, or peak layer, its Qi and elements, resource props, and the
// real townsfolk currently visiting.
class LocalAreaPanel {
public:
    void draw(app::GameSession& session, float width, float height,
              const Assets* assets = nullptr);

private:
    void drawMap(app::GameSession& session, float width, float height);
    void drawInspector(app::GameSession& session);

    TownProjection projection_;
    const Assets* assets_{nullptr};
    int selectedX_{-1};
    int selectedY_{-1};
    float zoom_{1.0f};
    TownPoint pan_{0.0f, 0.0f};
    bool fitPending_{true};
    std::string areaKey_;
};

} // namespace terra::ui
