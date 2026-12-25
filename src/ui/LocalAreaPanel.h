#pragma once

#include "TownProjection.h"
#include "NpcMarkerHit.h"
#include "app/GameSession.h"
#include "systems/TownWalkController.h"
#include "systems/WildernessMotion.h"

#include <imgui.h>

#include <cstdint>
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
              const Assets* assets, std::string& openNpcId);

private:
    void drawMap(app::GameSession& session, float width, float height);
    void drawInspector(app::GameSession& session);
    void startWalkTo(app::GameSession& session,
                     const systems::GridPoint& target);
    systems::GridPoint playerCell() const;
    // Resolves and caches per-cell ground/sprite textures for the current
    // area so the frame loop does no string building or map lookups.
    void ensureTextureCache(const systems::LocalArea& area);
    // Refreshes visitors/beasts once per frame; beasts are cached until the
    // area, day, or kill set changes because generating them rebuilds the map.
    void refreshPopulationCache(app::GameSession& session,
                                const std::string& areaId);

    struct CellTextureCache {
        ImTextureID texture{0};
        ImTextureID sprite{0};
        std::string name;
        ImU32 tint{IM_COL32(255, 255, 255, 255)};
        float phase{0.0f};
        bool diamond{false};
        bool mirrorU{false};
        bool mirrorV{false};
    };

    TownProjection projection_;
    const Assets* assets_{nullptr};
    // Transient real-time walk, copied from the authored wilds: this
    // controller is the source of truth while walking; each committed cell
    // is written to the session (which rolls the per-cell travel encounter
    // there). No per-step clock or attunement cost.
    systems::TownWalkController walk_;
    systems::GridPoint lastCommittedWalk_{-1, -1};
    std::uint64_t startedAttackApproachSerial_{0};
    std::string pendingOpenNpcId_;
    systems::WildernessMotion visitorMotion_;
    int selectedX_{-1};
    int selectedY_{-1};
    float zoom_{1.0f};
    TownPoint pan_{0.0f, 0.0f};
    bool fitPending_{true};
    bool followPlayer_{true};
    bool avoidHazards_{true};
    std::string areaKey_;
    std::string textureCacheAreaId_;
    const Assets* textureCacheAssets_{nullptr};
    std::vector<CellTextureCache> cellTextures_;
    std::vector<int> groundOrder_;
    std::vector<systems::GridPoint> walkableCells_;
    std::vector<int> visibleCellsScratch_;
    std::vector<NpcHitCandidate> npcHitCandidatesScratch_;
    std::vector<const core::Npc*> visitors_;
    std::vector<systems::WildBeast> beasts_;
    std::string beastsAreaId_;
    long long beastsDay_{-1};
    std::size_t beastsKillCount_{0};
    long long beastsKillStamp_{0};
};

} // namespace terra::ui
