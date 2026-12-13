#pragma once

#include "TownProjection.h"
#include "app/GameSession.h"

#include <string>

namespace terra::ui {

// Isometric strategic atlas. It renders the existing 25x19 travel graph and
// keeps travel on the same GameSession commands as the old flat map.
class RealmMapPanel {
public:
    void draw(app::GameSession& session, float width, float height);

private:
    void drawMap(app::GameSession& session, float width, float height);
    void drawInspector(app::GameSession& session);

    TownProjection projection_;
    std::string selectedNodeId_;
    float zoom_{1.0f};
    TownPoint pan_{0.0f, 0.0f};
    bool fitPending_{true};
};

} // namespace terra::ui
