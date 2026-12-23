#include "TownMapPanel.h"

#include "GroundTileUv.h"
#include "NpcMarkerHit.h"
#include "components/Panel.h"
#include "systems/PlaceLayout.h"
#include "systems/PlacePopulation.h"
#include "systems/TownLayoutEngine.h"
#include "theme/Assets.h"
#include "theme/Tokens.h"
#include "visuals/Visuals.h"

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>
#include <numeric>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace terra::ui {
namespace {

// Town palette. Kept local to the map panel so the rest of the codex palette
// stays focused on chrome; every value still flows through one table.
const ImVec4 kStreet{0.155f, 0.168f, 0.185f, 1.0f};
const ImVec4 kPlaza{0.345f, 0.292f, 0.172f, 1.0f};
const ImVec4 kGarden{0.165f, 0.300f, 0.185f, 1.0f};
const ImVec4 kWater{0.135f, 0.235f, 0.375f, 1.0f};
const ImVec4 kGate{0.355f, 0.292f, 0.205f, 1.0f};
const ImVec4 kBuilding{0.335f, 0.228f, 0.198f, 1.0f};
const ImVec4 kDirt{0.300f, 0.250f, 0.200f, 1.0f};
const ImVec4 kOutline{0.095f, 0.098f, 0.108f, 1.0f};
const ImVec4 kNamedNpc{0.650f, 0.780f, 0.920f, 1.0f};
const ImVec4 kResidentNpc{0.480f, 0.580f, 0.680f, 1.0f};
const ImVec4 kBackgroundNpc{0.420f, 0.520f, 0.620f, 1.0f};

const registry::TownBuildingDefinition* findBuilding(
    const registry::TownDefinition& town, const std::string& id) {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(town.buildings.begin(), town.buildings.end(),
        [&id](const auto& building) { return building.id == id; });
    return found == town.buildings.end() ? nullptr : &*found;
}

ImVec2 toIm(TownPoint point) {
    return ImVec2(point.x, point.y);
}

ImVec4 shade(const ImVec4& color, float factor) {
    return ImVec4(color.x * factor, color.y * factor, color.z * factor, color.w);
}

// Bilinear point inside a screen-space quad ordered [0]=top, [1]=right,
// [2]=bottom, [3]=left for isometric cells (or corners for flat rects).
ImVec2 quadPoint(const TownPoint quad[4], float horizontal, float vertical) {
    const ImVec2 a = toIm(quad[0]);
    const ImVec2 b = toIm(quad[1]);
    const ImVec2 c = toIm(quad[2]);
    const ImVec2 d = toIm(quad[3]);
    const ImVec2 low{a.x + (b.x - a.x) * horizontal, a.y + (b.y - a.y) * horizontal};
    const ImVec2 high{d.x + (c.x - d.x) * horizontal, d.y + (c.y - d.y) * horizontal};
    return ImVec2(low.x + (high.x - low.x) * vertical,
        low.y + (high.y - low.y) * vertical);
}

// Wall quads are [baseA, baseB, topB, topA]; map local (s, t) onto them.
ImVec2 wallPoint(const TownPoint wall[4], float s, float t) {
    const ImVec2 bottomA = toIm(wall[0]);
    const ImVec2 bottomB = toIm(wall[1]);
    const ImVec2 topB = toIm(wall[2]);
    const ImVec2 topA = toIm(wall[3]);
    const ImVec2 bottom{bottomA.x + (bottomB.x - bottomA.x) * s,
        bottomA.y + (bottomB.y - bottomA.y) * s};
    const ImVec2 top{topA.x + (topB.x - topA.x) * s, topA.y + (topB.y - topA.y) * s};
    return ImVec2(bottom.x + (top.x - bottom.x) * t,
        bottom.y + (top.y - bottom.y) * t);
}

std::uint32_t hashText(const std::string& text) {
    std::uint32_t hash = 2166136261u;
    for (const unsigned char ch : text) {
        hash ^= ch;
        hash *= 16777619u;
    }
    return hash;
}

ImVec4 buildingRoofColor(const registry::TownBuildingDefinition& building) {
    const ImVec4 base = [&building]() {
        if (building.exteriorKind == "hall") return ImVec4{0.395f, 0.220f, 0.205f, 1.0f};
        if (building.exteriorKind == "library") return ImVec4{0.300f, 0.325f, 0.400f, 1.0f};
        if (building.exteriorKind == "farm") return ImVec4{0.340f, 0.320f, 0.205f, 1.0f};
        if (building.exteriorKind == "tavern") return ImVec4{0.405f, 0.280f, 0.185f, 1.0f};
        if (building.exteriorKind == "clinic") return ImVec4{0.365f, 0.365f, 0.340f, 1.0f};
        if (building.exteriorKind == "arena") return ImVec4{0.330f, 0.300f, 0.295f, 1.0f};
        if (building.exteriorKind == "house") return ImVec4{0.420f, 0.340f, 0.265f, 1.0f};
        return kBuilding;
    }();
    const float variation = static_cast<float>(hashText(building.id) % 100) / 1000.0f;
    return shade(base, 1.0f + variation);
}

float buildingHeightPx(const registry::TownBuildingDefinition& building,
                       const TownProjection& projection) {
    float storeys = 1.0f;
    if (building.exteriorKind == "hall" || building.exteriorKind == "library")
        storeys = 1.55f;
    else if (building.exteriorKind == "arena")
        storeys = 1.30f;
    else if (building.exteriorKind == "tavern")
        storeys = 1.15f;
    return projection.tileHeight * storeys;
}

struct WorldBounds {
    float minX{std::numeric_limits<float>::max()};
    float minY{std::numeric_limits<float>::max()};
    float maxX{std::numeric_limits<float>::lowest()};
    float maxY{std::numeric_limits<float>::lowest()};

    bool valid() const { return minX <= maxX && minY <= maxY; }

    void expand(TownPoint point) {
        minX = std::min(minX, point.x);
        minY = std::min(minY, point.y);
        maxX = std::max(maxX, point.x);
        maxY = std::max(maxY, point.y);
    }
};

WorldBounds sceneBounds(const registry::TownDefinition& town,
                        const TownProjection& projection, bool includeHeights) {
    WorldBounds bounds;
    for (const auto& cell : town.mapCells) {
        TownPoint quad[4];
        projection.cellQuadWorld(cell.gridX, cell.gridY, quad);
        for (const auto& point : quad) bounds.expand(point);
    }
    if (bounds.valid() && includeHeights) {
        for (const auto& building : town.buildings) {
            const float columnHeight = buildingHeightPx(building, projection);
            for (int y = building.gridY; y < building.gridY + building.height; ++y) {
                for (int x = building.gridX; x < building.gridX + building.width; ++x) {
                    TownPoint quad[4];
                    projection.cellQuadWorld(x, y, quad);
                    for (const auto& point : quad)
                        bounds.expand({point.x, point.y - columnHeight});
                }
            }
        }
    }
    if (!bounds.valid()) {
        bounds.minX = 0.0f;
        bounds.minY = 0.0f;
        bounds.maxX = static_cast<float>(std::max(1, town.mapWidth)) * projection.flatCell;
        bounds.maxY = static_cast<float>(std::max(1, town.mapHeight)) * projection.flatCell;
    }
    return bounds;
}

bool isWalkableForUi(const registry::TownDefinition& town, int x, int y) {
    return systems::TownMapEngine::walkable(town, x, y);
}

} // namespace

void TownMapPanel::ensureCache(const registry::TownDefinition& town,
                               const Assets* assets) {
    if (cacheValid_ && cacheTownId_ == town.id && cacheView_ == view_ &&
        cacheAssets_ == assets)
        return;

    groundCache_.assign(town.mapCells.size(), GroundCellCache{});
    for (std::size_t i = 0; i < town.mapCells.size(); ++i) {
        const auto& cell = town.mapCells[i];
        const std::string cellKey = cell.buildingId.empty()
            ? std::to_string(cell.gridX) + "," + std::to_string(cell.gridY)
            : cell.buildingId;
        const float pick = visuals::hash01(cellKey, 7u);
        const char* textureName = "ground_street";
        if (cell.kind == "plaza" || cell.kind == "gate")
            textureName = pick > 0.5f ? "ground_stone_b" : "ground_stone";
        else if (cell.kind == "garden")
            textureName = pick < 0.34f ? "ground_grass"
                : pick < 0.67f ? "ground_grass_b" : "ground_grass_c";
        else if (cell.kind == "water") textureName = "ground_water";
        else if (cell.kind == "dirt") textureName = "ground_dirt";
        else if (cell.kind == "building") textureName = "ground_dirt";
        else textureName = pick > 0.5f ? "ground_street_b" : "ground_street";

        GroundCellCache& cached = groundCache_[i];
        cached.textureName = textureName;
        cached.texture = assets != nullptr ? assets->texture(textureName) : 0;
        cached.diamond = assets != nullptr && assets->diamond(textureName);
        cached.phase = visuals::hash01(cellKey) * 6.283185f;
        cached.mirrorU = visuals::hash01(cellKey, 11u) > 0.5f;
        cached.mirrorV = visuals::hash01(cellKey, 13u) > 0.5f;
        for (int tuft = 0; tuft < 2; ++tuft)
            cached.tuftShift[tuft] = visuals::hash01(cell.kind,
                static_cast<unsigned>(tuft + cell.gridX * 31 + cell.gridY));
    }

    // Group ground cells by texture so the SDL_Renderer backend binds only a
    // handful of textures per frame instead of switching per cell. Ground
    // diamonds never overlap, so draw order within the floor pass is free.
    groundOrder_.resize(town.mapCells.size());
    std::iota(groundOrder_.begin(), groundOrder_.end(), 0);
    std::stable_sort(groundOrder_.begin(), groundOrder_.end(),
        [this](int a, int b) {
            return std::string_view(groundCache_[static_cast<std::size_t>(a)].textureName) <
                std::string_view(groundCache_[static_cast<std::size_t>(b)].textureName);
        });

    walkableCellsCache_.clear();
    for (const auto& cell : town.mapCells)
        if (isWalkableForUi(town, cell.gridX, cell.gridY))
            walkableCellsCache_.emplace_back(cell.gridX, cell.gridY);

    doorApproachByBuilding_.assign(town.buildings.size(), {-1, -1});
    for (std::size_t i = 0; i < town.buildings.size(); ++i) {
        int approachX = -1;
        int approachY = -1;
        if (systems::TownMapEngine::doorApproach(town, town.buildings[i],
                approachX, approachY))
            doorApproachByBuilding_[i] = {approachX, approachY};
    }

    buildingCellsAsc_.clear();
    for (const auto& building : town.buildings) {
        const ImVec4 roofColor = buildingRoofColor(building);
        for (int y = building.gridY; y < building.gridY + building.height; ++y) {
            for (int x = building.gridX; x < building.gridX + building.width; ++x) {
                BuildingCellCache entry;
                entry.building = &building;
                entry.cellX = x;
                entry.cellY = y;
                entry.depth = static_cast<float>(x + y);
                entry.phase = visuals::hash01(building.id + ":" +
                    std::to_string(x) + "," + std::to_string(y)) * 6.283185f;
                entry.roofColor = roofColor;
                buildingCellsAsc_.push_back(entry);
            }
        }
    }
    std::stable_sort(buildingCellsAsc_.begin(), buildingCellsAsc_.end(),
        [](const BuildingCellCache& a, const BuildingCellCache& b) {
            return a.depth < b.depth;
        });
    hoverCandidatesDesc_.assign(buildingCellsAsc_.rbegin(), buildingCellsAsc_.rend());

    // Buildings are drawn as single depth-sorted groups so each building emits
    // only a few batched commands (all walls, all roofs, then all details)
    // instead of switching textures on every footprint cell.
    buildingGroups_.clear();
    buildingGroups_.reserve(town.buildings.size());
    for (const auto& building : town.buildings) {
        BuildingRenderGroup group;
        group.building = &building;
        group.depth = static_cast<float>(
            building.gridX + building.width - 1 + building.gridY + building.height - 1) + 0.1f;
        group.phase = visuals::hash01(building.id) * 6.283185f;
        group.roofColor = buildingRoofColor(building);
        for (const auto& cell : buildingCellsAsc_)
            if (cell.building == &building) group.cellsAsc.push_back(cell);
        buildingGroups_.push_back(std::move(group));
    }
    std::stable_sort(buildingGroups_.begin(), buildingGroups_.end(),
        [](const BuildingRenderGroup& a, const BuildingRenderGroup& b) {
            if (a.depth != b.depth) return a.depth < b.depth;
            return a.building->id < b.building->id;
        });

    {
        TownProjection boundsProjection;
        boundsProjection.mode = view_;
        const WorldBounds bounds = sceneBounds(town, boundsProjection,
            view_ == TownViewMode::Isometric);
        sceneMinX_ = bounds.minX;
        sceneMinY_ = bounds.minY;
        sceneMaxX_ = bounds.maxX;
        sceneMaxY_ = bounds.maxY;
    }

    roofTextureId_ = assets != nullptr ? assets->texture("roof_tiles") : 0;
    wallTextureId_ = assets != nullptr ? assets->texture("wall_plaster") : 0;

    cacheTownId_ = town.id;
    cacheView_ = view_;
    cacheAssets_ = assets;
    cacheValid_ = true;
}

void TownMapPanel::resetForSession() {
    populationCache_ = {};
    npcTweens_.clear();
    npcByIdScratch_.clear();
    hoverPath_.clear();
    pathFromX_ = pathFromY_ = pathToX_ = pathToY_ = -1;
    lastKeyStepTime_ = -10.0;
    townId_.clear();
    fitPending_ = true;
    centerPending_ = false;
    userAdjusted_ = false;
    buildingActionsPopupRequested_ = false;
    zoom_ = 1.0f;
    panX_ = 0.0f;
    panY_ = 0.0f;
    follow_ = true;
    // Static geometry is registry-derived, so it can stay cached across runs.
    // Per-run state above is what can hold references to the old game.
}

void TownMapPanel::ensurePopulationCache(app::GameSession& session,
                                         const registry::TownDefinition& town,
                                         int hour,
                                         const core::TownSpaceState& space) {
    const systems::GridPoint player{space.playerGridX, space.playerGridY};
    auto& cache = populationCache_;
    // Player cell is intentionally not part of the key: invalidating on every
    // committed walk step regenerated the roster, anchors, and reachability
    // BFS several times per second while walking. Schedules only change hourly.
    if (cache.valid && cache.townId == town.id && cache.hour == hour)
        return;
    cache = {};
    cache.valid = true;
    cache.townId = town.id;
    cache.hour = hour;
    cache.playerCell = player;
    cache.roster = session.backgroundNpcs(town.id);
    cache.rosterIndex.reserve(cache.roster.size() * 2 + 1);
    for (std::size_t i = 0; i < cache.roster.size(); ++i)
        cache.rosterIndex.emplace(cache.roster[i].id, i);

    cache.slots = session.townNpcSlots(town, hour);
}

std::pair<int, int> TownMapPanel::doorApproachFor(std::size_t buildingIndex) const {
    if (buildingIndex < doorApproachByBuilding_.size())
        return doorApproachByBuilding_[buildingIndex];
    return {-1, -1};
}

void TownMapPanel::draw(app::GameSession& session, const registry::TownDefinition& town,
                        float width, float height, std::string& selectedBuildingId,
                        std::string& openNpcId, const Assets* assets) {
    const bool profile = std::getenv("TERRA_PROFILE") != nullptr;
    static int profileFrames = 0;
    static double profileMilliseconds = 0.0;
    const auto profileStart = std::chrono::steady_clock::now();
    openNpcId.clear();
    if (!beginPanel("world-town-map", nullptr, ImVec2(width, height), false)) {
        endPanel();
        return;
    }

    const auto& state = session.state();
    const auto& space = session.townSpace();
    const int hour = session.towns().currentHour(state);
    if (auto notice = session.consumeTownWalkNotice(); !notice.empty())
        session.setStatus(std::move(notice));

    view_ = TownViewMode::Isometric;
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const ImVec2 canvasSize(std::max(80.0f, available.x),
        std::max(100.0f, available.y));

    ImGui::BeginChild("##town-map-canvas", canvasSize, ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const ImVec2 canvasArea = ImGui::GetContentRegionAvail();
    const ImVec2 canvasEnd(canvasPos.x + canvasArea.x, canvasPos.y + canvasArea.y);
    if (canvasArea.x < 4.0f || canvasArea.y < 4.0f) {
        ImGui::EndChild();
        endPanel();
        return;
    }

    ImGui::InvisibleButton("##town-map-hit", canvasArea,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
            ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    TownProjection projection;
    projection.mode = view_;
    projection.origin = {canvasPos.x, canvasPos.y};
    projection.zoom = zoom_;
    projection.pan = {panX_, panY_};

    if (townId_ != town.id) {
        townId_ = town.id;
        fitPending_ = true;
        hoverPath_.clear();
        pathFromX_ = pathFromY_ = pathToX_ = pathToY_ = -1;
    }
    ensureCache(town, assets);
    if (std::abs(canvasArea.x - lastCanvasWidth_) > 0.5f ||
        std::abs(canvasArea.y - lastCanvasHeight_) > 0.5f) {
        lastCanvasWidth_ = canvasArea.x;
        lastCanvasHeight_ = canvasArea.y;
        if (!userAdjusted_) fitPending_ = true;
    }

    WorldBounds bounds;
    bounds.minX = sceneMinX_;
    bounds.minY = sceneMinY_;
    bounds.maxX = sceneMaxX_;
    bounds.maxY = sceneMaxY_;
    if (fitPending_) {
        const float padding = 24.0f;
        const float worldWidth = std::max(0.001f, bounds.maxX - bounds.minX);
        const float worldHeight = std::max(0.001f, bounds.maxY - bounds.minY);
        const float fitZoom = std::min((canvasArea.x - padding) / worldWidth,
            (canvasArea.y - padding) / worldHeight);
        zoom_ = std::clamp(fitZoom, 0.35f, 2.4f);
        panX_ = (canvasArea.x - worldWidth * zoom_) * 0.5f - bounds.minX * zoom_;
        panY_ = (canvasArea.y - worldHeight * zoom_) * 0.5f - bounds.minY * zoom_;
        fitPending_ = false;
        userAdjusted_ = false;
    }
    if (centerPending_) {
        const TownPoint center = projection.cellCenterWorld(space.playerGridX,
            space.playerGridY);
        panX_ = canvasArea.x * 0.5f - center.x * zoom_;
        panY_ = canvasArea.y * 0.5f - center.y * zoom_;
        centerPending_ = false;
        follow_ = true;
        userAdjusted_ = true;
    }

    // Wheel zoom anchored under the cursor.
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
        projection.pan = {panX_, panY_};
        projection.zoom = zoom_;
        const TownPoint before = projection.screenToWorld({mouse.x, mouse.y});
        zoom_ = std::clamp(zoom_ * std::pow(1.15f, ImGui::GetIO().MouseWheel),
            0.35f, 2.4f);
        panX_ = mouse.x - canvasPos.x - before.x * zoom_;
        panY_ = mouse.y - canvasPos.y - before.y * zoom_;
        userAdjusted_ = true;
    }

    // Right/middle drag pans. Left-click remains the walk/select action.
    const bool dragging = hovered &&
        (ImGui::IsMouseDragging(ImGuiMouseButton_Right) ||
            ImGui::IsMouseDragging(ImGuiMouseButton_Middle));
    if (dragging) {
        panX_ += ImGui::GetIO().MouseDelta.x;
        panY_ += ImGui::GetIO().MouseDelta.y;
        follow_ = false;
        userAdjusted_ = true;
    }

    // Follow the avatar smoothly while it walks.
    projection.pan = {panX_, panY_};
    projection.zoom = zoom_;
    const auto& walk = session.townWalk();
    if (follow_ && walk.active) {
        const float visualX = walk.visualFrom.x +
            (walk.visualTo.x - walk.visualFrom.x) * static_cast<float>(walk.stepProgress);
        const float visualY = walk.visualFrom.y +
            (walk.visualTo.y - walk.visualFrom.y) * static_cast<float>(walk.stepProgress);
        const TownPoint world = projection.cellCenterWorld(visualX, visualY);
        const TownPoint screen = projection.worldToScreen(world);
        const float targetX = canvasPos.x + canvasArea.x * 0.5f;
        const float targetY = canvasPos.y + canvasArea.y * 0.5f;
        panX_ += (targetX - screen.x) * 0.18f;
        panY_ += (targetY - screen.y) * 0.18f;
    }

    // Keep at least a corner of the town on screen.
    const float margin = 56.0f;
    const float mapMinX = panX_ + bounds.minX * zoom_;
    const float mapMaxX = panX_ + bounds.maxX * zoom_;
    const float mapMinY = panY_ + bounds.minY * zoom_;
    const float mapMaxY = panY_ + bounds.maxY * zoom_;
    if (mapMaxX < margin) panX_ += margin - mapMaxX;
    else if (mapMinX > canvasArea.x - margin)
        panX_ -= mapMinX - (canvasArea.x - margin);
    if (mapMaxY < margin) panY_ += margin - mapMaxY;
    else if (mapMinY > canvasArea.y - margin)
        panY_ -= mapMinY - (canvasArea.y - margin);

    projection.pan = {panX_, panY_};
    projection.zoom = zoom_;

    // Hit-test the frontmost building first in isometric, then the ground.
    const registry::TownBuildingDefinition* hoverBuilding = nullptr;
    int groundX = -1;
    int groundY = -1;
    if (hovered) {
        if (view_ == TownViewMode::Isometric) {
            // Pre-sorted front-to-back at cache build time; no per-frame
            // allocation or sort while the mouse moves.
            for (const auto& candidate : hoverCandidatesDesc_) {
                const float columnHeight =
                    buildingHeightPx(*candidate.building, projection) * zoom_;
                TownPoint base[4];
                TownPoint top[4];
                projection.cellQuadScreen(candidate.cellX, candidate.cellY, base);
                for (int i = 0; i < 4; ++i)
                    top[i] = {base[i].x, base[i].y - columnHeight};
                const TownPoint point{mouse.x, mouse.y};
                const bool roofHit = TownProjection::pointInQuad(point, top);
                const TownPoint rightWall[4] = {base[1], base[2], top[2], top[1]};
                const TownPoint leftWall[4] = {base[2], base[3], top[3], top[2]};
                if (roofHit || TownProjection::pointInQuad(point, rightWall) ||
                    TownProjection::pointInQuad(point, leftWall)) {
                    hoverBuilding = candidate.building;
                    break;
                }
            }
        }
        if (hoverBuilding == nullptr && projection.screenToCell({mouse.x, mouse.y},
                groundX, groundY) &&
            systems::TownMapEngine::inBounds(town, groundX, groundY)) {
            const std::string buildingId =
                systems::TownMapEngine::buildingAt(town, groundX, groundY);
            if (!buildingId.empty())
                hoverBuilding = findBuilding(town, buildingId);
        } else {
            groundX = -1;
            groundY = -1;
        }
    }

    // Hover route to the committed cell. Cached so the BFS does not run every
    // frame while the mouse rests on one tile.
    const bool hoverGround = hovered && hoverBuilding == nullptr && groundX >= 0;
    const bool hoverCellWalkable = hoverGround &&
        isWalkableForUi(town, groundX, groundY);
    if (hoverCellWalkable) {
        if (pathFromX_ != space.playerGridX || pathFromY_ != space.playerGridY ||
            pathToX_ != groundX || pathToY_ != groundY) {
            pathFromX_ = space.playerGridX;
            pathFromY_ = space.playerGridY;
            pathToX_ = groundX;
            pathToY_ = groundY;
            hoverPath_.clear();
            systems::TownMapEngine::walkingPath(town, pathFromX_, pathFromY_,
                pathToX_, pathToY_, hoverPath_);
        }
    } else {
        hoverPath_.clear();
        pathFromX_ = pathFromY_ = pathToX_ = pathToY_ = -1;
    }

    drawList->PushClipRect(canvasPos, canvasEnd, true);
    drawList->AddRectFilled(canvasPos, canvasEnd, tokens::toU32(tokens::Ink900));

    // Floor. Cells are visited grouped by texture (cached order) so the
    // renderer binds a handful of textures per frame instead of switching
    // per cell; ground diamonds never overlap so order is free here.
    const float clockTime = static_cast<float>(ImGui::GetTime());
    auto& visibleGround = visibleGroundScratch_;
    visibleGround.clear();
    if (visibleGround.capacity() < groundOrder_.size())
        visibleGround.reserve(groundOrder_.size());
    for (int cellIndex : groundOrder_) {
        const auto& cell = town.mapCells[static_cast<std::size_t>(cellIndex)];
        const GroundCellCache& cached = groundCache_[static_cast<std::size_t>(cellIndex)];
        TownPoint quad[4];
        projection.cellQuadScreen(cell.gridX, cell.gridY, quad);
        {
            // Viewport culling: skip cells whose quad is fully outside the
            // canvas (the clip rect alone still costs vertex/command work).
            float minX = quad[0].x, maxX = quad[0].x;
            float minY = quad[0].y, maxY = quad[0].y;
            for (int i = 1; i < 4; ++i) {
                minX = std::min(minX, quad[i].x);
                maxX = std::max(maxX, quad[i].x);
                minY = std::min(minY, quad[i].y);
                maxY = std::max(maxY, quad[i].y);
            }
            if (maxX < canvasPos.x || minX > canvasEnd.x ||
                maxY < canvasPos.y || minY > canvasEnd.y)
                continue;
        }
        visibleGround.push_back(cellIndex);
        ImVec4 color = kStreet;
        if (cell.kind == "plaza") color = kPlaza;
        else if (cell.kind == "garden") color = kGarden;
        else if (cell.kind == "dirt") color = kDirt;
        else if (cell.kind == "water") color = kWater;
        else if (cell.kind == "gate") color = kGate;
        else if (cell.kind == "building") {
            color = cell.buildingId == selectedBuildingId
                ? ImVec4(tokens::Gold700.x, tokens::Gold700.y, tokens::Gold700.z, 1.0f)
                : kBuilding;
        }
        if (hoverBuilding != nullptr && cell.buildingId == hoverBuilding->id)
            color = ImVec4(color.x + 0.08f, color.y + 0.08f, color.z + 0.08f, 1.0f);
        if (hoverGround && cell.gridX == groundX && cell.gridY == groundY)
            color = ImVec4(color.x + 0.10f, color.y + 0.10f, color.z + 0.10f, 1.0f);

        const ImTextureID texture = cached.texture;
        const ImVec2 quadIm[4] = {toIm(quad[0]), toIm(quad[1]),
            toIm(quad[2]), toIm(quad[3])};
        // Mirror the UVs per cell so repeated variants do not read as one
        // obvious stamp (precomputed in the cache).
        const float u0 = cached.mirrorU ? 1.0f : 0.0f;
        const float u1 = cached.mirrorU ? 0.0f : 1.0f;
        const float v0 = cached.mirrorV ? 1.0f : 0.0f;
        const float v1 = cached.mirrorV ? 0.0f : 1.0f;
        const ImVec2 uv[4] = {ImVec2(u0, v0), ImVec2(u1, v0),
            ImVec2(u1, v1), ImVec2(u0, v1)};
        // Town ground textures are near-white by design: multiply them by the
        // palette color instead of overlaying them at white alpha. Diamond
        // pixel tiles carry final colors, so they draw at white tint with
        // inscribed-diamond UVs (hover/selection outlines still apply).
        const ImU32 overlay = cached.diamond
            ? IM_COL32(255, 255, 255, 255)
            : tokens::toU32(color);
        const ImVec2 diamondUv[4] = {
            diamondGroundUv(0, cached.mirrorU, cached.mirrorV),
            diamondGroundUv(1, cached.mirrorU, cached.mirrorV),
            diamondGroundUv(2, cached.mirrorU, cached.mirrorV),
            diamondGroundUv(3, cached.mirrorU, cached.mirrorV)};

        if (view_ == TownViewMode::Flat) {
            // Textured quad replaces the fill (opaque multiply tint); the
            // fill underneath only broke texture batching and cost a draw
            // command per cell. Outlines are drawn in a second pass below so
            // consecutive same-texture cells batch into one command. Diamond
            // tiles keep the palette fill under their transparent corners.
            if (texture != 0) {
                if (cached.diamond)
                    drawList->AddRectFilled(toIm(quad[0]), toIm(quad[2]),
                        tokens::toU32(color));
                drawList->AddImage(texture, toIm(quad[0]), toIm(quad[2]),
                    ImVec2(u0, v0), ImVec2(u1, v1), overlay);
            } else
                drawList->AddRectFilled(toIm(quad[0]), toIm(quad[2]),
                    tokens::toU32(color));
        } else {
            if (texture != 0)
                drawList->AddImageQuad(texture, quadIm[0], quadIm[1], quadIm[2],
                    quadIm[3],
                    cached.diamond ? diamondUv[0] : uv[0],
                    cached.diamond ? diamondUv[1] : uv[1],
                    cached.diamond ? diamondUv[2] : uv[2],
                    cached.diamond ? diamondUv[3] : uv[3], overlay);
            else
                drawList->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), tokens::toU32(color));
        }
    }
    // Decorations are drawn after every ground image so their vector lines
    // share one default-texture batch instead of splitting each ground
    // texture batch between adjacent cells.
    for (int cellIndex : visibleGround) {
        const auto& cell = town.mapCells[static_cast<std::size_t>(cellIndex)];
        if (cell.kind != "water" && cell.kind != "garden") continue;
        const GroundCellCache& cached = groundCache_[static_cast<std::size_t>(cellIndex)];
        TownPoint quad[4];
        projection.cellQuadScreen(cell.gridX, cell.gridY, quad);
        const ImVec2 quadIm[4] = {toIm(quad[0]), toIm(quad[1]),
            toIm(quad[2]), toIm(quad[3])};
        if (cell.kind == "water") {
            visuals::waterShimmer(drawList, quadIm, clockTime, cached.phase,
                IM_COL32(190, 225, 255, 110));
        } else {
            for (int tuft = 0; tuft < 2; ++tuft) {
                const ImVec2 p = quadPoint(quad, 0.30f + 0.35f * tuft,
                    0.45f + 0.20f * cached.tuftShift[tuft]);
                const ImU32 blade = IM_COL32(90, 150, 90, 200);
                drawList->AddLine(p, ImVec2(p.x - 1.5f, p.y - 4.0f), blade, 1.0f);
                drawList->AddLine(p, ImVec2(p.x + 1.5f, p.y - 5.0f), blade, 1.0f);
                drawList->AddLine(p, ImVec2(p.x, p.y - 6.0f), blade, 1.0f);
            }
        }
    }
    if (view_ == TownViewMode::Flat) {
        // Outlines in a separate pass so they do not break up the grouped
        // textured batches above.
        for (int cellIndex : visibleGround) {
            const auto& cell = town.mapCells[static_cast<std::size_t>(cellIndex)];
            TownPoint quad[4];
            projection.cellQuadScreen(cell.gridX, cell.gridY, quad);
            drawList->AddRect(toIm(quad[0]), toIm(quad[2]),
                tokens::toU32(kOutline));
        }
    }

    // NPC stand cells come from PlacePopulation anchors (building doors,
    // plaza seats, gate posts), cached per (town, hour); markers fan out when
    // several people share a door cell.
    occupancyScratch_.clear();
    npcMarkersScratch_.clear();
    auto& npcMarkers = npcMarkersScratch_;
    const auto& walkableCells = walkableCellsCache_;
    ensurePopulationCache(session, town, hour, space);
    const auto& popCache = populationCache_;
    auto& npcById = npcByIdScratch_;
    npcById.clear();
    if (npcById.bucket_count() < state.world.npcs.size() * 2 + 1)
        npcById.reserve(state.world.npcs.size() * 2 + 1);
    for (const auto& npc : state.world.npcs)
        if (npc.alive && npc.settlementId == town.id)
            npcById.emplace(npc.persistentId, &npc);
    const double markerTime = ImGui::GetTime();
    for (const auto& slot : popCache.slots) {
        const core::Npc* npcPtr = nullptr;
        const systems::BackgroundNpc* bgPtr = nullptr;
        if (slot.npcId.rfind("bg:", 0) == 0) {
            const auto bgIt = popCache.rosterIndex.find(slot.npcId);
            if (bgIt != popCache.rosterIndex.end() &&
                bgIt->second < popCache.roster.size())
                bgPtr = &popCache.roster[bgIt->second];
        } else if (const auto it = npcById.find(slot.npcId);
                   it != npcById.end()) {
            npcPtr = it->second;
        }
        if (npcPtr == nullptr && bgPtr == nullptr) continue;
        const std::string& entryId = slot.npcId;
        int markerX = slot.cell.x;
        int markerY = slot.cell.y;
        if (markerX < 0 || !systems::TownMapEngine::walkable(town, markerX, markerY)) {
            // Fallback: spread across the streets by identity rather than
            // piling everyone on the plaza.
            if (!walkableCells.empty()) {
                const std::size_t spread = static_cast<std::size_t>(
                    hashText(entryId) % walkableCells.size());
                markerX = walkableCells[spread].first;
                markerY = walkableCells[spread].second;
            } else {
                markerX = town.mapWidth / 2;
                markerY = town.mapHeight / 2;
            }
        }
        const long long occupancyKey =
            (static_cast<long long>(markerX) << 32) |
            static_cast<long long>(static_cast<unsigned int>(markerY));
        const int fanSlot = occupancyScratch_[occupancyKey]++;
        auto tweenIt = npcTweens_.try_emplace(entryId).first;
        auto& tween = tweenIt->second;
        if (tween.started <= 0.0) {
            tween.fromX = static_cast<float>(markerX);
            tween.fromY = static_cast<float>(markerY);
            tween.toX = static_cast<float>(markerX);
            tween.toY = static_cast<float>(markerY);
            tween.started = markerTime;
        }
        if (tween.toX != static_cast<float>(markerX) ||
            tween.toY != static_cast<float>(markerY)) {
            const float progress = tween.started <= 0.0 ? 1.0f
                : static_cast<float>(std::clamp((markerTime - tween.started) / 1.5, 0.0, 1.0));
            const float eased = progress * progress * (3.0f - 2.0f * progress);
            tween.fromX = tween.fromX + (tween.toX - tween.fromX) * eased;
            tween.fromY = tween.fromY + (tween.toY - tween.fromY) * eased;
            tween.toX = static_cast<float>(markerX);
            tween.toY = static_cast<float>(markerY);
            tween.started = markerTime;
        }
        const float progress = tween.started <= 0.0 ? 1.0f
            : static_cast<float>(std::clamp((markerTime - tween.started) / 1.5, 0.0, 1.0));
        const float eased = progress * progress * (3.0f - 2.0f * progress);
        npcMarkers.push_back({npcPtr, bgPtr, markerX, markerY, fanSlot,
            static_cast<float>(fanSlot) * 2.399963f,
            tween.fromX + (tween.toX - tween.fromX) * eased,
            tween.fromY + (tween.toY - tween.fromY) * eased});
    }

    // Door markers belong to the floor layer; drawing them before the
    // building columns keeps them off the roofs.
    for (std::size_t buildingIndex = 0; buildingIndex < town.buildings.size();
         ++buildingIndex) {
        const auto& building = town.buildings[buildingIndex];
        const auto [approachX, approachY] = doorApproachByBuilding_[buildingIndex];
        if (approachX < 0)
            continue;
        const int insideX = std::clamp(approachX, building.gridX,
            building.gridX + building.width - 1);
        const int insideY = std::clamp(approachY, building.gridY,
            building.gridY + building.height - 1);
        const TownPoint outside = projection.cellCenterWorld(approachX, approachY);
        const TownPoint inside = projection.cellCenterWorld(insideX, insideY);
        const TownPoint threshold{outside.x + (inside.x - outside.x) * 0.35f,
            outside.y + (inside.y - outside.y) * 0.35f};
        const TownPoint screen = projection.worldToScreen(threshold);
        const float radius = std::max(1.5f, 2.0f * zoom_);
        drawList->AddCircleFilled(toIm(screen), radius + 1.0f,
            tokens::toU32(tokens::Ink900));
        drawList->AddCircleFilled(toIm(screen), radius,
            tokens::toU32(building.id == selectedBuildingId ? tokens::Gold500
                                                            : tokens::Gold700));
    }

    // Depth-sorted dynamic objects: people, then the player. Building groups
    // are merged in from their cached depth-sorted order below.
    auto& items = drawItemsScratch_;
    items.clear();
    if (items.capacity() < npcMarkers.size() + 1)
        items.reserve(npcMarkers.size() + 1);
    for (const auto& marker : npcMarkers) {
        DrawItem item;
        item.depth = marker.visualX + marker.visualY + 0.25f;
        item.kind = 1;
        item.npc = marker.npc;
        item.bg = marker.bg;
        item.slot = marker.slot;
        item.angle = marker.angle;
        item.visualX = marker.visualX;
        item.visualY = marker.visualY;
        items.push_back(item);
    }

    float visualX = static_cast<float>(space.playerGridX);
    float visualY = static_cast<float>(space.playerGridY);
    if (walk.active) {
        visualX = walk.visualFrom.x +
            (walk.visualTo.x - walk.visualFrom.x) * static_cast<float>(walk.stepProgress);
        visualY = walk.visualFrom.y +
            (walk.visualTo.y - walk.visualFrom.y) * static_cast<float>(walk.stepProgress);
    }
    {
        DrawItem item;
        item.depth = visualX + visualY + 0.35f;
        item.kind = 2;
        item.visualX = visualX;
        item.visualY = visualY;
        items.push_back(item);
    }
    std::sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) {
        if (a.depth != b.depth) return a.depth < b.depth;
        if (a.kind != b.kind) return a.kind < b.kind;
        return a.slot < b.slot;
    });

    const float npcRadius = view_ == TownViewMode::Flat
        ? std::max(1.6f, projection.flatCell * zoom_ * 0.15f)
        : std::max(1.6f, projection.tileWidth * zoom_ * 0.065f);
    const float playerRadius = view_ == TownViewMode::Flat
        ? std::max(2.4f, projection.flatCell * zoom_ * 0.25f)
        : std::max(2.8f, projection.tileWidth * zoom_ * 0.10f);

    const core::Npc* hoveredNpc = nullptr;
    const systems::BackgroundNpc* hoveredBg = nullptr;
    auto& npcHitCandidates = npcHitCandidatesScratch_;
    npcHitCandidates.clear();
    if (npcHitCandidates.capacity() < npcMarkers.size())
        npcHitCandidates.reserve(npcMarkers.size());
    int hitOrder = 0;
    const ImVec2 mousePosition = ImGui::GetIO().MousePos;
    const float clock = static_cast<float>(ImGui::GetTime());

    // Draw a whole building in three texture batches (walls, roofs, details)
    // instead of switching wall/roof/font textures on every footprint cell.
    const auto drawBuildingGroup = [&](const BuildingRenderGroup& group) {
        if (group.building == nullptr) return;
        const auto& building = *group.building;
        const float columnHeight = buildingHeightPx(building, projection) * zoom_;
        {
            // Cull the whole footprint column before emitting any geometry.
            float minX = canvasEnd.x + 1.0f;
            float maxX = canvasPos.x - 1.0f;
            float minY = canvasEnd.y + 1.0f;
            float maxY = canvasPos.y - 1.0f;
            const int gx[4] = {building.gridX, building.gridX + building.width,
                building.gridX, building.gridX + building.width};
            const int gy[4] = {building.gridY, building.gridY,
                building.gridY + building.height, building.gridY + building.height};
            for (int i = 0; i < 4; ++i) {
                const TownPoint base = projection.worldToScreen(
                    projection.gridVertexWorld(gx[i], gy[i]));
                minX = std::min(minX, base.x);
                maxX = std::max(maxX, base.x);
                minY = std::min(minY, base.y - columnHeight);
                maxY = std::max(maxY, base.y);
            }
            if (maxX < canvasPos.x || minX > canvasEnd.x ||
                maxY < canvasPos.y || minY > canvasEnd.y)
                return;
        }

        const ImVec4 roof = group.roofColor;
        const float phase = group.phase;
        const bool night = hour < 6 || hour >= 18;
        const ImTextureID roofTexture = roofTextureId_;
        const ImTextureID wallTexture = wallTextureId_;
        const ImVec2 uv[4] = {ImVec2(0.0f, 0.0f), ImVec2(1.0f, 0.0f),
            ImVec2(1.0f, 1.0f), ImVec2(0.0f, 1.0f)};
        const auto drawWallFace = [&](const TownPoint wall[4], const ImVec4& color) {
            const ImVec2 wallIm[4] = {toIm(wall[0]), toIm(wall[1]),
                toIm(wall[2]), toIm(wall[3])};
            if (wallTexture != 0)
                drawList->AddImageQuad(wallTexture, wallIm[0], wallIm[1],
                    wallIm[2], wallIm[3], uv[0], uv[1], uv[2], uv[3],
                    tokens::toU32(color));
            else
                drawList->AddQuadFilled(wallIm[0], wallIm[1], wallIm[2],
                    wallIm[3], tokens::toU32(color));
        };
        const auto drawWallWindows = [&](const TownPoint wall[4]) {
            const ImVec2 wallIm[4] = {toIm(wall[0]), toIm(wall[1]),
                toIm(wall[2]), toIm(wall[3])};
            const ImVec2 glowCenter{(wallIm[0].x + wallIm[2].x) * 0.5f,
                (wallIm[0].y + wallIm[2].y) * 0.5f};
            for (int window = 0; window < 2; ++window) {
                const float s = 0.30f + 0.40f * static_cast<float>(window);
                const ImVec2 tl = wallPoint(wall, s - 0.10f, 0.68f);
                const ImVec2 tr = wallPoint(wall, s + 0.10f, 0.68f);
                const ImVec2 br = wallPoint(wall, s + 0.10f, 0.46f);
                const ImVec2 bl = wallPoint(wall, s - 0.10f, 0.46f);
                if (night) {
                    const auto outward = [&](ImVec2 p) {
                        const float dx = p.x - glowCenter.x;
                        const float dy = p.y - glowCenter.y;
                        const float length = std::max(0.001f, std::sqrt(dx * dx + dy * dy));
                        return ImVec2(p.x + dx / length * 1.8f,
                            p.y + dy / length * 1.8f);
                    };
                    drawList->AddQuadFilled(outward(tl), outward(tr),
                        outward(br), outward(bl), IM_COL32(255, 190, 90, 42));
                }
                drawList->AddQuadFilled(tl, tr, br, bl, night
                    ? IM_COL32(242, 196, 118, 235)
                    : IM_COL32(116, 138, 150, 170));
                drawList->AddQuad(tl, tr, br, bl, tokens::toU32(kOutline), 1.0f);
                drawList->AddLine(ImVec2((tl.x + bl.x) * 0.5f, (tl.y + bl.y) * 0.5f),
                    ImVec2((tr.x + br.x) * 0.5f, (tr.y + br.y) * 0.5f),
                    tokens::toU32(kOutline), 1.0f);
            }
        };

        // Pass 1: all outer walls share wallTexture, so they form one batch.
        for (const auto& cell : group.cellsAsc) {
            const bool eastWall = cell.cellX + 1 >= building.gridX + building.width;
            const bool southWall = cell.cellY + 1 >= building.gridY + building.height;
            if (!eastWall && !southWall) continue;
            TownPoint base[4];
            TownPoint top[4];
            projection.cellQuadScreen(cell.cellX, cell.cellY, base);
            for (int i = 0; i < 4; ++i)
                top[i] = {base[i].x, base[i].y - columnHeight};
            if (eastWall) {
                const TownPoint wall[4] = {base[1], base[2], top[2], top[1]};
                drawWallFace(wall, shade(roof, 0.66f));
            }
            if (southWall) {
                const TownPoint wall[4] = {base[2], base[3], top[3], top[2]};
                drawWallFace(wall, shade(roof, 0.52f));
            }
        }

        // Pass 2: all roof tops share roofTexture, so they form one batch.
        for (const auto& cell : group.cellsAsc) {
            TownPoint base[4];
            TownPoint top[4];
            projection.cellQuadScreen(cell.cellX, cell.cellY, base);
            for (int i = 0; i < 4; ++i)
                top[i] = {base[i].x, base[i].y - columnHeight};
            const ImVec2 roofIm[4] = {toIm(top[0]), toIm(top[1]),
                toIm(top[2]), toIm(top[3])};
            if (roofTexture != 0)
                drawList->AddImageQuad(roofTexture, roofIm[0], roofIm[1],
                    roofIm[2], roofIm[3], uv[0], uv[1], uv[2], uv[3],
                    tokens::toU32(roof));
            else
                drawList->AddQuadFilled(roofIm[0], roofIm[1], roofIm[2], roofIm[3],
                    tokens::toU32(roof));
        }

        // Pass 3: vector details, windows, text, smoke, and highlights all use
        // the default atlas texture, so they form one final batch.
        const bool selected = building.id == selectedBuildingId;
        const bool hover = hoverBuilding != nullptr && building.id == hoverBuilding->id;
        for (const auto& cell : group.cellsAsc) {
            TownPoint base[4];
            TownPoint top[4];
            projection.cellQuadScreen(cell.cellX, cell.cellY, base);
            for (int i = 0; i < 4; ++i)
                top[i] = {base[i].x, base[i].y - columnHeight};
            const bool eastWall = cell.cellX + 1 >= building.gridX + building.width;
            const bool southWall = cell.cellY + 1 >= building.gridY + building.height;
            const ImVec2 roofIm[4] = {toIm(top[0]), toIm(top[1]),
                toIm(top[2]), toIm(top[3])};
            // Tile courses run parallel to the roof's north edge.
            for (int band = 1; band < 4; ++band) {
                const float t = static_cast<float>(band) / 4.0f;
                const ImVec2 a{roofIm[0].x + (roofIm[3].x - roofIm[0].x) * t,
                    roofIm[0].y + (roofIm[3].y - roofIm[0].y) * t};
                const ImVec2 b{roofIm[1].x + (roofIm[2].x - roofIm[1].x) * t,
                    roofIm[1].y + (roofIm[2].y - roofIm[1].y) * t};
                drawList->AddLine(a, b, IM_COL32(20, 20, 24, 55), 1.0f);
            }
            drawList->AddLine(
                ImVec2((roofIm[0].x + roofIm[1].x) * 0.5f,
                    (roofIm[0].y + roofIm[1].y) * 0.5f),
                ImVec2((roofIm[3].x + roofIm[2].x) * 0.5f,
                    (roofIm[3].y + roofIm[2].y) * 0.5f),
                tokens::toU32(shade(roof, 1.30f)), 1.0f);

            if (eastWall) {
                const TownPoint wall[4] = {base[1], base[2], top[2], top[1]};
                drawWallWindows(wall);
            }
            if (southWall) {
                const TownPoint southWallQuad[4] = {base[2], base[3], top[3], top[2]};
                drawWallWindows(southWallQuad);
                const bool frontCell = cell.cellY ==
                        building.gridY + building.height - 1 &&
                    cell.cellX == building.gridX + building.width / 2;
                if (frontCell) {
                    const ImVec2 dl = wallPoint(southWallQuad, 0.36f, 0.0f);
                    const ImVec2 dr = wallPoint(southWallQuad, 0.64f, 0.0f);
                    const ImVec2 tr = wallPoint(southWallQuad, 0.64f, 0.52f);
                    const ImVec2 tl = wallPoint(southWallQuad, 0.36f, 0.52f);
                    drawList->AddQuadFilled(dl, dr, tr, tl, IM_COL32(54, 40, 30, 255));
                    drawList->AddQuad(dl, dr, tr, tl, tokens::toU32(kOutline), 1.0f);
                    const ImVec2 lanternPos = wallPoint(southWallQuad, 0.78f, 0.58f);
                    visuals::lantern(drawList, lanternPos,
                        std::max(1.3f, 2.2f * zoom_), clock, phase, night);
                }
            }

            // One chimney per building, on its back cell, with smoke and a
            // forge flame where fire makes sense.
            if (cell.cellX == building.gridX && cell.cellY == building.gridY) {
                const ImVec2 center{
                    (roofIm[0].x + roofIm[1].x + roofIm[2].x + roofIm[3].x) * 0.25f,
                    (roofIm[0].y + roofIm[1].y + roofIm[2].y + roofIm[3].y) * 0.25f};
                const ImVec2 chimneyMin{center.x - 2.4f * zoom_,
                    center.y - 5.0f * zoom_};
                const ImVec2 chimneyMax{center.x + 2.4f * zoom_,
                    center.y + 1.5f * zoom_};
                drawList->AddRectFilled(chimneyMin, chimneyMax,
                    IM_COL32(74, 60, 52, 255), 1.0f);
                drawList->AddRect(chimneyMin, chimneyMax,
                    tokens::toU32(kOutline), 1.0f);
                visuals::smoke(drawList, ImVec2(center.x, chimneyMin.y),
                    9.0f * zoom_, clock, phase, IM_COL32(196, 196, 196, 90));
                const std::string& kind = building.exteriorKind;
                if (kind == "forge" || kind == "tavern" || kind == "farm") {
                    visuals::flame(drawList, ImVec2(center.x, chimneyMin.y),
                        7.0f * zoom_, clock, phase, IM_COL32(230, 120, 50, 220),
                        IM_COL32(250, 180, 80, 230), IM_COL32(255, 235, 170, 240));
                }
            }

            const bool northEdge = cell.cellY == building.gridY;
            const bool westEdge = cell.cellX == building.gridX;
            const auto roofEdge = [&](int a, int b, ImU32 color, float thickness) {
                drawList->AddLine(toIm(top[a]), toIm(top[b]), color, thickness);
            };
            if (northEdge) roofEdge(0, 1, tokens::toU32(kOutline), 1.0f);
            if (eastWall) roofEdge(1, 2, tokens::toU32(kOutline), 1.0f);
            if (southWall) roofEdge(2, 3, tokens::toU32(kOutline), 1.0f);
            if (westEdge) roofEdge(3, 0, tokens::toU32(kOutline), 1.0f);
            if (selected) {
                const ImU32 gold = tokens::toU32(tokens::Gold500);
                if (northEdge) roofEdge(0, 1, gold, 2.0f);
                if (eastWall) roofEdge(1, 2, gold, 2.0f);
                if (southWall) roofEdge(2, 3, gold, 2.0f);
                if (westEdge) roofEdge(3, 0, gold, 2.0f);
            } else if (hover) {
                const ImU32 gold =
                    tokens::toU32(tokens::withAlpha(tokens::Gold300, 0.85f));
                if (northEdge) roofEdge(0, 1, gold, 1.5f);
                if (eastWall) roofEdge(1, 2, gold, 1.5f);
                if (southWall) roofEdge(2, 3, gold, 1.5f);
                if (westEdge) roofEdge(3, 0, gold, 1.5f);
            }
        }

        // Farm readiness badge, drawn once at the building's roof centre.
        if (building.serviceType == "farm") {
            const auto farmIt = session.state().farms.find(building.id);
            if (farmIt != session.state().farms.end()) {
                int ready = 0;
                for (const auto& farmCell : farmIt->second.cells)
                    if (farmCell.stage == core::FarmStage::Ready) ++ready;
                if (ready > 0) {
                    const TownPoint centerWorld = projection.cellCenterWorld(
                        building.gridX + (building.width - 1) * 0.5f,
                        building.gridY + (building.height - 1) * 0.5f);
                    TownPoint centerScreen = projection.worldToScreen(centerWorld);
                    centerScreen.y -= columnHeight;
                    const ImVec2 center(centerScreen.x, centerScreen.y);
                    drawList->AddCircleFilled(center, 8.0f * zoom_,
                        tokens::toU32(tokens::Gold500), 16);
                    char badge[16];
                    std::snprintf(badge, sizeof(badge), "%d", ready);
                    const ImVec2 textSize = ImGui::CalcTextSize(badge);
                    drawList->AddText(ImVec2(center.x - textSize.x * 0.5f,
                            center.y - textSize.y * 0.5f),
                        tokens::toU32(tokens::Ink900), badge);
                }
            }
        }
    };

    const auto drawDynamicItem = [&](const DrawItem& item) {
        if (item.kind == 1 && (item.npc != nullptr || item.bg != nullptr)) {
            const TownPoint world = projection.cellCenterWorld(item.visualX, item.visualY);
            const TownPoint center = projection.worldToScreen(world);
            if (center.x < canvasPos.x - 100.0f || center.x > canvasEnd.x + 100.0f ||
                center.y < canvasPos.y - 120.0f || center.y > canvasEnd.y + 40.0f)
                return;
            const float radius = npcRadius * (item.slot == 0 ? 1.0f : 0.9f);
            const float fan = item.slot == 0 ? 0.0f
                : radius * (1.5f + 0.9f * std::sqrt(static_cast<float>(item.slot)));
            const float x = center.x + std::cos(item.angle) * fan;
            const float y = center.y + std::sin(item.angle) * fan;
            const ImVec2 feet(x, y);
            const float figureHeight = std::max(4.0f, radius * 3.0f);
            const float facing = std::sin(clock * 0.8f + item.angle) * 0.6f;
            const float bob = std::sin(clock * 2.2f + item.angle) * 0.6f;
            const bool isBackground = item.bg != nullptr;
            const bool named = isBackground ||
                item.npc->persistentId.rfind("born_", 0) != 0;
            visuals::figure(drawList, feet, figureHeight,
                isBackground ? tokens::toU32(kBackgroundNpc)
                             : (named ? tokens::toU32(kNamedNpc)
                                      : tokens::toU32(kResidentNpc)),
                tokens::toU32(tokens::Gold700), IM_COL32(226, 200, 170, 255),
                facing, bob, tokens::toU32(kOutline));
            npcHitCandidates.push_back(
                {ImVec2(x, y - figureHeight * 0.5f),
                 std::max(12.0f, figureHeight * 0.6f),
                 isBackground ? item.bg->id : item.npc->persistentId, hitOrder++});
            if (zoom_ >= 0.8f && named) {
                drawList->AddText(ImVec2(x + radius + 3.0f, y - 7.0f),
                    tokens::toU32(tokens::withAlpha(tokens::Paper100, 0.9f)),
                    isBackground ? item.bg->name.c_str()
                                 : item.npc->character.name.c_str());
            }
        } else if (item.kind == 2) {
            const TownPoint center = projection.cellCenterWorld(item.visualX,
                item.visualY);
            const TownPoint screen = projection.worldToScreen(center);
            const float figureHeight = std::max(5.0f, playerRadius * 3.4f);
            const float facing = walk.active
                ? std::clamp(static_cast<float>(walk.visualTo.x - walk.visualFrom.x),
                    -1.0f, 1.0f) : 0.0f;
            const float bob = walk.active
                ? std::sin(clock * 9.0f) * 0.8f : std::sin(clock * 1.8f) * 0.4f;
            const float pulse = 0.5f + 0.5f * std::sin(clock * 2.0f);
            drawList->AddCircleFilled(ImVec2(screen.x, screen.y),
                playerRadius * (1.4f + pulse * 0.5f),
                IM_COL32(230, 190, 90, static_cast<int>(24 + pulse * 20)), 16);
            visuals::figure(drawList, toIm(screen), figureHeight,
                tokens::toU32(tokens::Gold500), tokens::toU32(tokens::Paper100),
                IM_COL32(232, 206, 176, 255), facing, bob, tokens::toU32(kOutline));
        }
    };

    const std::size_t buildingCount =
        view_ == TownViewMode::Isometric ? buildingGroups_.size() : 0;
    std::size_t groupIndex = 0;
    std::size_t itemIndex = 0;
    while (groupIndex < buildingCount || itemIndex < items.size()) {
        const bool drawGroup = itemIndex >= items.size() ||
            (groupIndex < buildingCount &&
             buildingGroups_[groupIndex].depth <= items[itemIndex].depth);
        if (drawGroup) drawBuildingGroup(buildingGroups_[groupIndex++]);
        else drawDynamicItem(items[itemIndex++]);
    }

    // NPC hit-test (screen space, generous circles): hover highlight and
    // hand cursor; the click handler below consumes NPC clicks.
    if (hovered) {
        const int hitIndex = pickNpcMarker(npcHitCandidates, mousePosition);
        if (hitIndex >= 0) {
            const auto& candidate =
                npcHitCandidates[static_cast<std::size_t>(hitIndex)];
            if (candidate.npcId.rfind("bg:", 0) == 0) {
                const auto bgIt = populationCache_.rosterIndex.find(candidate.npcId);
                if (bgIt != populationCache_.rosterIndex.end() &&
                    bgIt->second < populationCache_.roster.size())
                    hoveredBg = &populationCache_.roster[bgIt->second];
            } else {
                for (const auto& npc : state.world.npcs)
                    if (npc.persistentId == candidate.npcId) hoveredNpc = &npc;
            }
            if (hoveredNpc != nullptr || hoveredBg != nullptr) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                drawList->AddCircle(candidate.center, candidate.radius + 3.0f,
                    tokens::toU32(tokens::Gold500), 0, 1.8f);
            }
        }
    }

    // Hover tooltip and walking ETA.
    if (hovered) {
        if (hoveredBg != nullptr) {
            std::string organizationName;
            for (const auto& org : session.data().organizations())
                if (org.id == hoveredBg->organizationId) organizationName = org.name;
            std::string place = systems::PopulaceEngine::anchorKindAt(
                                       *hoveredBg, hour) == "gate"
                ? "the gate"
                : "in the square";
            const std::string loc =
                systems::PopulaceEngine::locationAt(*hoveredBg, hour, town);
            for (const auto& candidate : town.buildings)
                if (candidate.id == loc) place = candidate.name;
            ImGui::SetTooltip("%s\n%s%s%s\n%s\nClick to talk",
                hoveredBg->name.c_str(), hoveredBg->occupation.c_str(),
                organizationName.empty() ? "" : " | ",
                organizationName.c_str(), place.c_str());
        } else if (hoveredNpc != nullptr) {
            std::string place = "elsewhere";
            if (!hoveredNpc->currentLocationId.empty()) {
                for (const auto& candidate : town.buildings)
                    if (candidate.id == hoveredNpc->currentLocationId)
                        place = candidate.name;
            }
            ImGui::SetTooltip("%s\n%s\n%s\nClick to talk",
                hoveredNpc->character.name.c_str(),
                hoveredNpc->occupation.c_str(), place.c_str());
        } else if (hoverBuilding != nullptr) {
            ImGui::SetTooltip("%s\n%s | hours %d-%d", hoverBuilding->name.c_str(),
                hoverBuilding->serviceType.c_str(), hoverBuilding->openHour,
                hoverBuilding->closeHour);
        } else if (groundX >= 0) {
            const int minutes = hoverPath_.size() > 1
                ? static_cast<int>(std::ceil(
                    static_cast<double>(hoverPath_.size() - 1) *
                    std::max(0.1, session.balance().townSpace.minutesPerCell) /
                    std::max(0.1, session.townWalkSpeedMultiplier())))
                : 0;
            const auto* cell = systems::TownMapEngine::cellAt(town, groundX, groundY);
            if (!hoverCellWalkable) {
                ImGui::SetTooltip("%s (%d,%d)\nYou cannot walk here.",
                    cell != nullptr ? cell->kind.c_str() : "Blocked", groundX, groundY);
            } else {
                ImGui::SetTooltip("Street (%d,%d)\n%d min on foot", groundX, groundY,
                    minutes);
                if (!hoverPath_.empty()) {
                    const TownPoint end = projection.cellCenterScreen(groundX, groundY);
                    char label[32];
                    std::snprintf(label, sizeof(label), "%d min", minutes);
                    drawList->AddText(ImVec2(end.x + 7.0f, end.y - 8.0f),
                        tokens::toU32(tokens::Gold300), label);
                }
            }
        }
    }

    // Clicking an NPC opens their conversation (consuming the click);
    // clicking a building selects it; clicking open ground starts/reroutes a
    // real-time walk.
    if (clicked) {
        if (hoveredBg != nullptr) {
            openNpcId = hoveredBg->id;
        } else if (hoveredNpc != nullptr) {
            openNpcId = hoveredNpc->persistentId;
        } else if (hoverBuilding != nullptr) {
            selectedBuildingId = hoverBuilding->id;
            buildingActionsPopupRequested_ = true;
        } else if (groundX >= 0) {
            if (!isWalkableForUi(town, groundX, groundY)) {
                session.setStatus("You cannot walk there.");
            } else {
                core::Command command;
                command.type = core::CommandType::WalkInTown;
                command.gridX = groundX;
                command.gridY = groundY;
                session.setStatus(session.execute(command).message);
            }
        }
    }

    // Keyboard steering. Holding a direction keeps stepping once each cell
    // completes; a new direction cancels a longer route.
    const bool mapFocus = hovered ||
        ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    if (mapFocus && !ImGui::GetIO().WantTextInput) {
        const double now = ImGui::GetTime();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
            session.townWalk().active) {
            session.cancelTownWalk();
            session.setStatus("You stop walking.");
        }
        int dx = 0;
        int dy = 0;
        bool edge = false;
        if (ImGui::IsKeyPressed(ImGuiKey_W, false) ||
            ImGui::IsKeyPressed(ImGuiKey_UpArrow, false)) {
            dy = -1;
            edge = true;
        } else if (ImGui::IsKeyPressed(ImGuiKey_S, false) ||
                   ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) {
            dy = 1;
            edge = true;
        } else if (ImGui::IsKeyPressed(ImGuiKey_A, false) ||
                   ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) {
            dx = -1;
            edge = true;
        } else if (ImGui::IsKeyPressed(ImGuiKey_D, false) ||
                   ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) {
            dx = 1;
            edge = true;
        }
        if (!edge && !session.townWalk().active) {
            if (ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_UpArrow)) dy = -1;
            else if (ImGui::IsKeyDown(ImGuiKey_S) || ImGui::IsKeyDown(ImGuiKey_DownArrow)) dy = 1;
            else if (ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_LeftArrow)) dx = -1;
            else if (ImGui::IsKeyDown(ImGuiKey_D) || ImGui::IsKeyDown(ImGuiKey_RightArrow)) dx = 1;
            if ((dx != 0 || dy != 0) && now - lastKeyStepTime_ < 0.12)
                dx = dy = 0;
        }
        if ((edge || (dx != 0 || dy != 0)) && (dx != 0 || dy != 0)) {
            if (edge && session.townWalk().active) session.cancelTownWalk();
            const int targetX = space.playerGridX + dx;
            const int targetY = space.playerGridY + dy;
            if (isWalkableForUi(town, targetX, targetY)) {
                core::Command command;
                command.type = core::CommandType::WalkInTown;
                command.gridX = targetX;
                command.gridY = targetY;
                const auto result = session.execute(command);
                if (!result.success) session.setStatus(result.message);
                lastKeyStepTime_ = now;
            }
        }
    }

    drawList->PopClipRect();
    ImGui::EndChild();

    if (buildingActionsPopupRequested_) {
        ImGui::OpenPopup("##town-building-actions");
        buildingActionsPopupRequested_ = false;
    }
    if (ImGui::BeginPopup("##town-building-actions")) {
        if (const auto* selected = findBuilding(town, selectedBuildingId)) {
        ImGui::TextColored(tokens::Gold500, "%s", selected->name.c_str());
        ImGui::TextDisabled("%s | open %d-%d", selected->serviceType.c_str(),
            selected->openHour, selected->closeHour);
        int approachX = -1;
        int approachY = -1;
        const bool canApproach = systems::TownMapEngine::doorApproach(town, *selected,
            approachX, approachY);
        ImGui::BeginDisabled(!canApproach);
        if (ImGui::Button("Walk to door")) {
            core::Command command;
            command.type = core::CommandType::WalkInTown;
            command.gridX = approachX;
            command.gridY = approachY;
            session.setStatus(session.execute(command).message);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Enter")) {
            core::Command command;
            command.type = core::CommandType::EnterBuilding;
            command.targetId = selected->id;
            session.setStatus(session.execute(command).message);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        if (!canApproach) ImGui::TextDisabled("No open street reaches this door.");
        const std::string doorKey = selected->id + ":front";
        bool frontOpen = false;
        if (const auto found = space.doors.find(doorKey); found != space.doors.end())
            frontOpen = found->second.open || found->second.broken;
        for (const auto& door : selected->doors) {
            if (door.id != "front") continue;
            if (door.access == "public" && hour >= door.openHour && hour < door.closeHour)
                frontOpen = true;
        }
        ImGui::TextDisabled("Front door: %s", frontOpen ? "open" : "locked");
        }
        ImGui::EndPopup();
    }

    endPanel();
    if (profile) {
        const auto now = std::chrono::steady_clock::now();
        profileMilliseconds += std::chrono::duration<double, std::milli>(now - profileStart).count();
        if (++profileFrames == 120) {
            std::printf("[profile] town-map avg %.3f ms/frame (%d cells, %zu buildings, %zu world NPCs)\n",
                profileMilliseconds / profileFrames, static_cast<int>(town.mapCells.size()),
                town.buildings.size(), session.state().world.npcs.size());
            profileFrames = 0;
            profileMilliseconds = 0.0;
        }
    }
}

} // namespace terra::ui
