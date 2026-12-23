#pragma once

#include "TownProjection.h"
#include "NpcMarkerHit.h"
#include "app/GameSession.h"
#include "systems/PopulaceEngine.h"
#include "systems/TownMapEngine.h"

#include <imgui.h>

#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace terra::ui {

class Assets;

// Walkable town map with a shared camera for the flat and isometric views.
// All simulation reads go through GameSession; all geometry goes through
// TownProjection, so the two renderers cannot disagree about a cell.
//
// Performance: static per-town data (ground texture picks/phases, grouped
// ground draw order, sorted building cells, door approaches, walkable cells)
// is cached once per town/view/assets change. The per-frame path only reuses
// scratch vectors, so drawing allocates nothing in steady state.
class TownMapPanel {
public:
    void draw(app::GameSession& session, const registry::TownDefinition& town,
              float width, float height, std::string& selectedBuildingId,
              std::string& openNpcId, const Assets* assets = nullptr);
    // Clears all per-run caches and view state when a new run or load starts.
    void resetForSession();

private:
    struct GroundCellCache {
        const char* textureName{""};
        ImTextureID texture{0};
        float phase{0.0f};
        float tuftShift[2]{0.0f, 0.0f};
        bool mirrorU{false};
        bool mirrorV{false};
        bool diamond{false};
    };
    struct BuildingCellCache {
        const registry::TownBuildingDefinition* building{nullptr};
        int cellX{0};
        int cellY{0};
        float depth{0.0f};
        float phase{0.0f};
        ImVec4 roofColor{0.0f, 0.0f, 0.0f, 1.0f};
    };
    struct NpcMarker {
        const core::Npc* npc{nullptr};
        const systems::BackgroundNpc* bg{nullptr};
        int cellX{0};
        int cellY{0};
        int slot{0};
        float angle{0.0f};
        float visualX{0.0f};
        float visualY{0.0f};
    };
    struct BuildingRenderGroup {
        const registry::TownBuildingDefinition* building{nullptr};
        float depth{0.0f};
        float phase{0.0f};
        ImVec4 roofColor{0.0f, 0.0f, 0.0f, 1.0f};
        std::vector<BuildingCellCache> cellsAsc;
    };
    struct DrawItem {
        float depth{0.0f};
        int kind{0}; // 1 npc, 2 player
        const core::Npc* npc{nullptr};
        const systems::BackgroundNpc* bg{nullptr};
        int slot{0};
        float angle{0.0f};
        float visualX{0.0f};
        float visualY{0.0f};
    };

    // Builds the static caches for one town/view/assets combination.
    void ensureCache(const registry::TownDefinition& town, const Assets* assets);
    // Cached background-populace roster + bound NPC slots for one
    // (town, hour) combination; rebuilt only when they change.
    struct PopulationCache {
        bool valid{false};
        std::string townId;
        int hour{-1};
        systems::GridPoint playerCell{-1, -1};
        std::vector<systems::BackgroundNpc> roster;
        std::unordered_map<std::string, std::size_t> rosterIndex;
        std::vector<systems::NpcSlot> slots;
    };
    void ensurePopulationCache(app::GameSession& session,
                               const registry::TownDefinition& town, int hour,
                               const core::TownSpaceState& space);
    PopulationCache populationCache_;
    // Cached door approach for buildings[index], or {-1,-1} when none.
    std::pair<int, int> doorApproachFor(std::size_t buildingIndex) const;

    TownViewMode view_{TownViewMode::Isometric};
    float zoom_{1.0f};
    float panX_{0.0f};
    float panY_{0.0f};
    bool follow_{true};
    bool fitPending_{true};
    bool centerPending_{false};
    bool userAdjusted_{false};
    bool buildingActionsPopupRequested_{false};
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

    // Static cache (rebuilt by ensureCache).
    bool cacheValid_{false};
    std::string cacheTownId_;
    TownViewMode cacheView_{TownViewMode::Isometric};
    const Assets* cacheAssets_{nullptr};
    std::vector<GroundCellCache> groundCache_;
    std::vector<int> groundOrder_;
    std::vector<BuildingCellCache> buildingCellsAsc_;
    std::vector<BuildingRenderGroup> buildingGroups_;
    std::vector<BuildingCellCache> hoverCandidatesDesc_;
    std::vector<std::pair<int, int>> doorApproachByBuilding_;
    std::vector<std::pair<int, int>> walkableCellsCache_;
    ImTextureID roofTextureId_{0};
    ImTextureID wallTextureId_{0};
    float sceneMinX_{0.0f};
    float sceneMinY_{0.0f};
    float sceneMaxX_{0.0f};
    float sceneMaxY_{0.0f};

    // Reused per-frame scratch (capacity retained across frames).
    std::vector<NpcMarker> npcMarkersScratch_;
    std::vector<DrawItem> drawItemsScratch_;
    std::vector<int> visibleGroundScratch_;
    std::vector<NpcHitCandidate> npcHitCandidatesScratch_;
    std::unordered_map<long long, int> occupancyScratch_;
    std::unordered_map<std::string, systems::GridPoint> npcSlotCells_;
    std::unordered_map<std::string, const core::Npc*> npcByIdScratch_;
};

} // namespace terra::ui
