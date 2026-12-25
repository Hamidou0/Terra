#pragma once

#include "TownProjection.h"
#include "app/GameSession.h"

#include <imgui.h>

#include <string>
#include <vector>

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
    // Resolves and caches per-cell biome/hazard textures and palette bases
    // for the current region so the frame loop does no string building,
    // registry lookups, or texture-map finds.
    void ensureTextureCache(const systems::WorldRegion& region,
                            const registry::GameDataRegistry& data,
                            const std::string& townId);

    struct CellTextureCache {
        ImTextureID texture{0};
        ImTextureID hazardTexture{0};
        std::string name;
        ImU32 paletteBase{0};
        bool mirrorU{false};
        bool mirrorV{false};
        bool diamond{false};
    };

    TownProjection projection_;
    // Selected region cell; (-1,-1) means nothing selected.
    int selectedX_{-1};
    int selectedY_{-1};
    bool qiOverlay_{true};
    bool textures_{true};
    bool avoidHazards_{true};
    const Assets* assets_{nullptr};
    float zoom_{1.0f};
    TownPoint pan_{0.0f, 0.0f};
    bool fitPending_{true};
    std::string textureCacheTownId_;
    const Assets* textureCacheAssets_{nullptr};
    int textureCacheWidth_{-1};
    int textureCacheHeight_{-1};
    std::vector<CellTextureCache> cellTextures_;
    std::vector<int> groundOrder_;
};

} // namespace terra::ui
