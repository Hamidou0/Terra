#pragma once

#include "TownProjection.h"
#include "app/GameSession.h"

#include <string>

namespace terra::ui {

class Assets;

// Isometric regional atlas. It renders the walkable Voronoi region around the
// current town, colours it by biome, and sends movement through WalkWorld /
// EnterWorldCell so the atlas and the local wilderness always agree.
class RealmMapPanel {
public:
    void draw(app::GameSession& session, float width, float height,
              const Assets* assets = nullptr);

private:
    void drawMap(app::GameSession& session, float width, float height);
    void drawInspector(app::GameSession& session);

    TownProjection projection_;
    // Selected region cell; (-1,-1) means nothing selected.
    int selectedX_{-1};
    int selectedY_{-1};
    bool qiOverlay_{true};
    bool textures_{true};
    const Assets* assets_{nullptr};
    float zoom_{1.0f};
    TownPoint pan_{0.0f, 0.0f};
    bool fitPending_{true};
};

} // namespace terra::ui
