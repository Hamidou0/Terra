#pragma once

#include "TownProjection.h"
#include "NpcMarkerHit.h"
#include "app/GameSession.h"
#include "systems/TownWalkController.h"
#include "systems/WildernessMotion.h"
#include "systems/WildsMapEngine.h"

#include <imgui.h>

#include <cstdint>
#include <string>
#include <vector>

namespace terra::ui {

class Assets;

// Walkable local wilderness scene. The generator is deterministic from the
// location id, and the walk controller is transient: saving outdoors keeps the
// location id, and loading rebuilds the map at its entrance.
class WildsMapPanel {
public:
    void draw(app::GameSession& session, float width, float height,
              const Assets* assets, std::string& openNpcId);

private:
    void resetFor(app::GameSession& session,
                  const registry::LocationDefinition& location,
                  const registry::TownDefinition& town);
    void drawMap(app::GameSession& session, const registry::LocationDefinition& location,
                 float width, float height);
    void drawInspector(app::GameSession& session,
                       const registry::LocationDefinition& location);
    void startWalkTo(app::GameSession& session,
                     const systems::GridPoint& target);
    systems::GridPoint playerCell() const;
    // Resolves and caches per-cell ground/sprite textures for the current
    // map so the frame loop does no string building or map lookups.
    void ensureTextureCache();
    // Refreshes visitors/beasts once per frame; beasts are cached until the
    // day or kill set changes because generating wildlife rebuilds the map.
    void refreshPopulationCache(app::GameSession& session,
                                const std::string& locationId);

    struct CellTextureCache {
        ImTextureID texture{0};
        ImTextureID sprite{0};
        std::string name;
        ImU32 tint{IM_COL32(255, 255, 255, 255)};
        float spriteSize{0.0f};
        bool diamond{false};
        bool mirrorU{false};
        bool mirrorV{false};
    };

    std::string locationId_;
    systems::WildsMap map_;
    systems::TownWalkController walk_;
    TownProjection projection_;
    const Assets* assets_{nullptr};
    float zoom_{1.0f};
    TownPoint pan_{0.0f, 0.0f};
    bool fitPending_{true};
    bool followPlayer_{true};
    std::string textureCacheLocationId_;
    const Assets* textureCacheAssets_{nullptr};
    std::vector<CellTextureCache> cellTextures_;
    std::vector<int> groundOrder_;
    std::vector<systems::GridPoint> freeCells_;
    std::vector<int> visibleCellsScratch_;
    std::vector<NpcHitCandidate> npcHitCandidatesScratch_;
    std::vector<const core::Npc*> visitors_;
    std::vector<systems::WildBeast> beasts_;
    std::string beastsLocationId_;
    long long beastsDay_{-1};
    std::size_t beastsKillCount_{0};
    long long beastsKillStamp_{0};
    systems::GridPoint lastCommittedWalk_{-1, -1};
    std::uint64_t startedAttackApproachSerial_{0};
    std::string pendingOpenNpcId_;
    systems::WildernessMotion visitorMotion_;
};

} // namespace terra::ui
