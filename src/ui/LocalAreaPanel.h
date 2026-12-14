#pragma once

#include "TownProjection.h"
#include "app/GameSession.h"

#include <imgui.h>

#include <string>
#include <vector>

namespace terra::systems {
struct LocalArea;
}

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
    // Resolves and caches per-cell ground/sprite textures for the current
    // area so the frame loop does no string building or map lookups.
    void ensureTextureCache(const systems::LocalArea& area);

    struct CellTextureCache {
        ImTextureID texture{0};
        ImTextureID sprite{0};
        std::string name;
        int alpha{190};
        float phase{0.0f};
    };

    TownProjection projection_;
    const Assets* assets_{nullptr};
    int selectedX_{-1};
    int selectedY_{-1};
    float zoom_{1.0f};
    TownPoint pan_{0.0f, 0.0f};
    bool fitPending_{true};
    std::string areaKey_;
    std::string textureCacheAreaId_;
    const Assets* textureCacheAssets_{nullptr};
    std::vector<CellTextureCache> cellTextures_;
};

} // namespace terra::ui
