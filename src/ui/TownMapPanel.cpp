#include "TownMapPanel.h"

#include "components/Panel.h"
#include "theme/Tokens.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <string>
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
const ImVec4 kOutline{0.095f, 0.098f, 0.108f, 1.0f};
const ImVec4 kNamedNpc{0.650f, 0.780f, 0.920f, 1.0f};
const ImVec4 kResidentNpc{0.480f, 0.580f, 0.680f, 1.0f};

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

struct NpcMarker {
    const core::Npc* npc{nullptr};
    int cellX{0};
    int cellY{0};
    int slot{0};
    float angle{0.0f};
    float visualX{0.0f};
    float visualY{0.0f};
};

struct DrawItem {
    float depth{0.0f};
    int kind{0}; // 0 building cell, 1 npc, 2 player
    const registry::TownBuildingDefinition* building{nullptr};
    const core::Npc* npc{nullptr};
    int cellX{0};
    int cellY{0};
    int slot{0};
    float angle{0.0f};
    float visualX{0.0f};
    float visualY{0.0f};
};

} // namespace

void TownMapPanel::draw(app::GameSession& session, const registry::TownDefinition& town,
                        float width, float height, std::string& selectedBuildingId) {
    if (!beginPanel("world-town-map", "Town Map", ImVec2(width, height), false)) {
        endPanel();
        return;
    }

    const auto& state = session.state();
    const auto& space = session.townSpace();
    const int hour = session.towns().currentHour(state);
    if (auto notice = session.consumeTownWalkNotice(); !notice.empty())
        session.setStatus(std::move(notice));

    ImGui::TextDisabled("Day %lld %02d:00  |  you are at (%d,%d)  |  %dx%d streets",
        state.world.day, hour, space.playerGridX, space.playerGridY,
        town.mapWidth, town.mapHeight);

    const auto viewButton = [this](const char* label, TownViewMode mode) {
        const bool selected = view_ == mode;
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, tokens::Gold700);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens::Gold500);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, tokens::Gold500);
        }
        if (ImGui::SmallButton(label) && view_ != mode) {
            view_ = mode;
            fitPending_ = true;
            userAdjusted_ = false;
        }
        if (selected) ImGui::PopStyleColor(3);
    };
    viewButton("Flat", TownViewMode::Flat);
    ImGui::SameLine();
    viewButton("Isometric", TownViewMode::Isometric);
    ImGui::SameLine();
    if (ImGui::SmallButton("Fit")) {
        fitPending_ = true;
        follow_ = false;
        userAdjusted_ = false;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Center")) {
        centerPending_ = true;
        follow_ = true;
        userAdjusted_ = true;
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Follow", &follow_) && follow_ && !session.townWalk().active)
        centerPending_ = true;

    if (session.townWalk().active) {
        const auto& walk = session.townWalk();
        const double minutes = std::ceil(walk.remainingCells() *
            std::max(1, session.balance().townSpace.minutesPerCell) /
            std::max(0.1, session.townWalkSpeedMultiplier()));
        ImGui::SameLine();
        ImGui::TextColored(tokens::Gold300, "Walking - %.0f min", minutes);
        ImGui::SameLine();
        if (ImGui::SmallButton("Stop")) {
            session.cancelTownWalk();
            session.setStatus("You stop walking.");
        }
    }

    const ImVec2 available = ImGui::GetContentRegionAvail();
    // Footer: two hint lines, a separator, the selected-building line, the
    // action row, and the door status line. The action row is frame-height
    // tall, so estimate with that instead of plain text spacing.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float footerHeight = ImGui::GetTextLineHeightWithSpacing() * 5.0f +
        ImGui::GetFrameHeightWithSpacing() + style.ItemSpacing.y * 2.0f + 12.0f;
    const ImVec2 canvasSize(std::max(80.0f, available.x),
        std::max(100.0f, available.y - footerHeight));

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
    if (std::abs(canvasArea.x - lastCanvasWidth_) > 0.5f ||
        std::abs(canvasArea.y - lastCanvasHeight_) > 0.5f) {
        lastCanvasWidth_ = canvasArea.x;
        lastCanvasHeight_ = canvasArea.y;
        if (!userAdjusted_) fitPending_ = true;
    }

    const WorldBounds bounds = sceneBounds(town, projection,
        view_ == TownViewMode::Isometric);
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
            struct Candidate {
                const registry::TownBuildingDefinition* building;
                int x;
                int y;
                float depth;
            };
            std::vector<Candidate> candidates;
            for (const auto& building : town.buildings) {
                for (int y = building.gridY; y < building.gridY + building.height; ++y) {
                    for (int x = building.gridX; x < building.gridX + building.width; ++x) {
                        candidates.push_back({&building, x, y,
                            static_cast<float>(x + y)});
                    }
                }
            }
            std::sort(candidates.begin(), candidates.end(),
                [](const Candidate& a, const Candidate& b) { return a.depth > b.depth; });
            for (const auto& candidate : candidates) {
                const float columnHeight =
                    buildingHeightPx(*candidate.building, projection) * zoom_;
                TownPoint base[4];
                TownPoint top[4];
                projection.cellQuadScreen(candidate.x, candidate.y, base);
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

    // Floor.
    for (const auto& cell : town.mapCells) {
        TownPoint quad[4];
        projection.cellQuadScreen(cell.gridX, cell.gridY, quad);
        ImVec4 color = kStreet;
        if (cell.kind == "plaza") color = kPlaza;
        else if (cell.kind == "garden") color = kGarden;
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

        if (view_ == TownViewMode::Flat) {
            drawList->AddRectFilled(toIm(quad[0]), toIm(quad[2]),
                tokens::toU32(color));
            drawList->AddRect(toIm(quad[0]), toIm(quad[2]),
                tokens::toU32(kOutline));
        } else {
            drawList->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                toIm(quad[3]), tokens::toU32(color));
        }
    }

    // NPC markers share the old door-approach placement and fan out when
    // several people stand at one door.
    std::map<std::pair<int, int>, int> occupancy;
    std::vector<NpcMarker> npcMarkers;
    for (const auto& npc : state.world.npcs) {
        if (!npc.alive || npc.settlementId != town.id) continue;
        int markerX = -1;
        int markerY = -1;
        const registry::TownBuildingDefinition* spot =
            findBuilding(town, npc.currentLocationId);
        // Current locations can be outdoor ids that are not town buildings;
        // fall back to the home door rather than piling everyone on the plaza.
        if (spot == nullptr) spot = findBuilding(town, npc.homeId);
        if (spot != nullptr)
            systems::TownMapEngine::doorApproach(town, *spot, markerX, markerY);
        if (markerX < 0) {
            markerX = town.mapWidth / 2;
            markerY = town.mapHeight / 2;
            for (const auto& mapCell : town.mapCells) {
                if (mapCell.kind == "plaza") {
                    markerX = mapCell.gridX;
                    markerY = mapCell.gridY;
                    break;
                }
            }
        }
        const int slot = occupancy[{markerX, markerY}]++;
        const double now = ImGui::GetTime();
        auto& tween = npcTweens_[npc.persistentId];
        if (tween.started <= 0.0) {
            tween.fromX = static_cast<float>(markerX);
            tween.fromY = static_cast<float>(markerY);
            tween.toX = static_cast<float>(markerX);
            tween.toY = static_cast<float>(markerY);
            tween.started = now;
        }
        if (tween.toX != static_cast<float>(markerX) ||
            tween.toY != static_cast<float>(markerY)) {
            const float progress = tween.started <= 0.0 ? 1.0f
                : static_cast<float>(std::clamp((now - tween.started) / 1.5, 0.0, 1.0));
            const float eased = progress * progress * (3.0f - 2.0f * progress);
            tween.fromX = tween.fromX + (tween.toX - tween.fromX) * eased;
            tween.fromY = tween.fromY + (tween.toY - tween.fromY) * eased;
            tween.toX = static_cast<float>(markerX);
            tween.toY = static_cast<float>(markerY);
            tween.started = now;
        }
        const float progress = tween.started <= 0.0 ? 1.0f
            : static_cast<float>(std::clamp((now - tween.started) / 1.5, 0.0, 1.0));
        const float eased = progress * progress * (3.0f - 2.0f * progress);
        npcMarkers.push_back({&npc, markerX, markerY, slot,
            static_cast<float>(slot) * 2.399963f,
            tween.fromX + (tween.toX - tween.fromX) * eased,
            tween.fromY + (tween.toY - tween.fromY) * eased});
    }

    // Door markers belong to the floor layer; drawing them before the
    // building columns keeps them off the roofs.
    for (const auto& building : town.buildings) {
        int approachX = -1;
        int approachY = -1;
        if (!systems::TownMapEngine::doorApproach(town, building, approachX,
                approachY))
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

    // Depth-sorted objects: building columns, people, then the player.
    std::vector<DrawItem> items;
    items.reserve(town.buildings.size() * 4 + npcMarkers.size() + 1);
    if (view_ == TownViewMode::Isometric) {
        for (const auto& building : town.buildings) {
            for (int y = building.gridY; y < building.gridY + building.height; ++y) {
                for (int x = building.gridX; x < building.gridX + building.width; ++x) {
                    DrawItem item;
                    item.depth = static_cast<float>(x + y);
                    item.kind = 0;
                    item.building = &building;
                    item.cellX = x;
                    item.cellY = y;
                    items.push_back(item);
                }
            }
        }
    }
    for (const auto& marker : npcMarkers) {
        DrawItem item;
        item.depth = marker.visualX + marker.visualY + 0.25f;
        item.kind = 1;
        item.npc = marker.npc;
        item.cellX = marker.cellX;
        item.cellY = marker.cellY;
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
        if (std::abs(a.depth - b.depth) < 1.0e-4f) return a.kind < b.kind;
        return a.depth < b.depth;
    });

    const float npcRadius = view_ == TownViewMode::Flat
        ? std::max(1.6f, projection.flatCell * zoom_ * 0.15f)
        : std::max(1.6f, projection.tileWidth * zoom_ * 0.065f);
    const float playerRadius = view_ == TownViewMode::Flat
        ? std::max(2.4f, projection.flatCell * zoom_ * 0.25f)
        : std::max(2.8f, projection.tileWidth * zoom_ * 0.10f);

    const core::Npc* hoveredNpc = nullptr;
    float hoveredNpcDistance = 1.0e9f;
    const ImVec2 mousePosition = ImGui::GetIO().MousePos;

    for (const auto& item : items) {
        if (item.kind == 0 && item.building != nullptr) {
            const float columnHeight =
                buildingHeightPx(*item.building, projection) * zoom_;
            TownPoint base[4];
            TownPoint top[4];
            projection.cellQuadScreen(item.cellX, item.cellY, base);
            for (int i = 0; i < 4; ++i)
                top[i] = {base[i].x, base[i].y - columnHeight};
            const ImVec4 roof = buildingRoofColor(*item.building);
            const bool eastWall = item.cellX + 1 >=
                item.building->gridX + item.building->width;
            const bool southWall = item.cellY + 1 >=
                item.building->gridY + item.building->height;
            // Only the two visible outer faces are drawn; shared internal
            // faces would stripe the block and add nothing.
            if (eastWall)
                drawList->AddQuadFilled(toIm(base[1]), toIm(base[2]), toIm(top[2]),
                    toIm(top[1]), tokens::toU32(shade(roof, 0.70f)));
            if (southWall)
                drawList->AddQuadFilled(toIm(base[2]), toIm(base[3]), toIm(top[3]),
                    toIm(top[2]), tokens::toU32(shade(roof, 0.56f)));
            drawList->AddQuadFilled(toIm(top[0]), toIm(top[1]), toIm(top[2]),
                toIm(top[3]), tokens::toU32(roof));
            const bool northEdge = item.cellY == item.building->gridY;
            const bool westEdge = item.cellX == item.building->gridX;
            const auto roofEdge = [&](int a, int b, ImU32 color, float thickness) {
                drawList->AddLine(toIm(top[a]), toIm(top[b]), color, thickness);
            };
            if (northEdge) roofEdge(0, 1, tokens::toU32(kOutline), 1.0f);
            if (eastWall) roofEdge(1, 2, tokens::toU32(kOutline), 1.0f);
            if (southWall) roofEdge(2, 3, tokens::toU32(kOutline), 1.0f);
            if (westEdge) roofEdge(3, 0, tokens::toU32(kOutline), 1.0f);
            if (item.building->serviceType == "farm") {
                const auto farmIt = session.state().farms.find(item.building->id);
                if (farmIt != session.state().farms.end()) {
                    int ready = 0;
                    for (const auto& cell : farmIt->second.cells)
                        if (cell.stage == core::FarmStage::Ready) ++ready;
                    if (ready > 0) {
                        const ImVec2 center(
                            (toIm(top[0]).x + toIm(top[1]).x + toIm(top[2]).x +
                                toIm(top[3]).x) * 0.25f,
                            (toIm(top[0]).y + toIm(top[1]).y + toIm(top[2]).y +
                                toIm(top[3]).y) * 0.25f);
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
            if (item.building->id == selectedBuildingId) {
                const ImU32 gold = tokens::toU32(tokens::Gold500);
                if (northEdge) roofEdge(0, 1, gold, 2.0f);
                if (eastWall) roofEdge(1, 2, gold, 2.0f);
                if (southWall) roofEdge(2, 3, gold, 2.0f);
                if (westEdge) roofEdge(3, 0, gold, 2.0f);
            } else if (hoverBuilding != nullptr &&
                       item.building->id == hoverBuilding->id) {
                const ImU32 gold =
                    tokens::toU32(tokens::withAlpha(tokens::Gold300, 0.85f));
                if (northEdge) roofEdge(0, 1, gold, 1.5f);
                if (eastWall) roofEdge(1, 2, gold, 1.5f);
                if (southWall) roofEdge(2, 3, gold, 1.5f);
                if (westEdge) roofEdge(3, 0, gold, 1.5f);
            }
        } else if (item.kind == 1 && item.npc != nullptr) {
            const TownPoint world = projection.cellCenterWorld(item.visualX, item.visualY);
            const TownPoint center = projection.worldToScreen(world);
            const float radius = npcRadius * (item.slot == 0 ? 1.0f : 0.9f);
            const float fan = item.slot == 0 ? 0.0f
                : radius * (1.5f + 0.9f * std::sqrt(static_cast<float>(item.slot)));
            const float x = center.x + std::cos(item.angle) * fan;
            const float y = center.y + std::sin(item.angle) * fan;
            drawList->AddCircleFilled(ImVec2(x, y + radius * 0.8f), radius * 1.1f,
                tokens::toU32(tokens::withAlpha(tokens::Ink900, 0.45f)));
            const bool named = item.npc->persistentId.rfind("born_", 0) != 0;
            drawList->AddCircleFilled(ImVec2(x, y), radius,
                tokens::toU32(named ? kNamedNpc : kResidentNpc));
            drawList->AddCircle(ImVec2(x, y), radius, tokens::toU32(kOutline), 0, 1.0f);
            const float hoverDistance = std::hypot(mousePosition.x - x,
                mousePosition.y - y);
            if (hoverDistance < radius + 5.0f && hoverDistance < hoveredNpcDistance) {
                hoveredNpcDistance = hoverDistance;
                hoveredNpc = item.npc;
            }
            if (zoom_ >= 0.8f && named) {
                drawList->AddText(ImVec2(x + radius + 3.0f, y - 7.0f),
                    tokens::toU32(tokens::withAlpha(tokens::Paper100, 0.9f)),
                    item.npc->character.name.c_str());
            }
        } else if (item.kind == 2) {
            const TownPoint center = projection.cellCenterWorld(item.visualX,
                item.visualY);
            const TownPoint screen = projection.worldToScreen(center);
            drawList->AddCircleFilled(ImVec2(screen.x, screen.y + playerRadius * 0.75f),
                playerRadius * 1.15f,
                tokens::toU32(tokens::withAlpha(tokens::Ink900, 0.5f)));
            drawList->AddCircleFilled(toIm(screen), playerRadius,
                tokens::toU32(tokens::Gold500));
            drawList->AddCircle(toIm(screen), playerRadius + 1.0f,
                tokens::toU32(tokens::Gold300), 0, 1.2f);
            drawList->AddCircle(toIm(screen), playerRadius,
                tokens::toU32(kOutline), 0, 1.0f);
        }
    }

    // Routes are a navigation affordance, so they are drawn over the
    // building columns instead of being hidden behind roofs. The floor-level
    // scene still reads correctly; only the guide line floats.
    const auto drawRoute = [&](const std::vector<systems::GridPoint>& route,
                               ImU32 color, float thickness, bool dots) {
        for (std::size_t i = 1; i < route.size(); ++i) {
            const TownPoint a = projection.cellCenterScreen(route[i - 1].x,
                route[i - 1].y);
            const TownPoint b = projection.cellCenterScreen(route[i].x, route[i].y);
            drawList->AddLine(toIm(a), toIm(b), color, thickness);
            if (dots)
                drawList->AddCircleFilled(toIm(b), std::max(1.0f, 1.8f * zoom_), color);
        }
        if (!route.empty()) {
            const TownPoint end = projection.cellCenterScreen(route.back().x,
                route.back().y);
            drawList->AddCircle(toIm(end), std::max(4.0f, 6.0f * zoom_), color, 0,
                1.5f);
        }
    };
    if (hoverPath_.size() > 1)
        drawRoute(hoverPath_, tokens::toU32(tokens::withAlpha(tokens::Gold300, 0.82f)),
            std::max(1.5f, 2.0f * zoom_), true);
    if (walk.active && !walk.path.empty()) {
        const std::size_t first = walk.nextIndex > 0 ? walk.nextIndex - 1 : 0;
        std::vector<systems::GridPoint> remaining(walk.path.begin() + first,
            walk.path.end());
        drawRoute(remaining, tokens::toU32(tokens::withAlpha(tokens::Gold300, 0.9f)),
            std::max(1.8f, 2.4f * zoom_), true);
    }

    // Hover tooltip and walking ETA.
    if (hovered) {
        if (hoveredNpc != nullptr) {
            std::string place = "elsewhere";
            if (!hoveredNpc->currentLocationId.empty()) {
                for (const auto& candidate : town.buildings)
                    if (candidate.id == hoveredNpc->currentLocationId)
                        place = candidate.name;
            }
            ImGui::SetTooltip("%s\n%s\n%s", hoveredNpc->character.name.c_str(),
                hoveredNpc->occupation.c_str(), place.c_str());
        } else if (hoverBuilding != nullptr) {
            ImGui::SetTooltip("%s\n%s | hours %d-%d", hoverBuilding->name.c_str(),
                hoverBuilding->serviceType.c_str(), hoverBuilding->openHour,
                hoverBuilding->closeHour);
        } else if (groundX >= 0) {
            const int minutes = hoverPath_.size() > 1
                ? static_cast<int>(std::ceil(
                    static_cast<double>(hoverPath_.size() - 1) *
                    std::max(1, session.balance().townSpace.minutesPerCell) /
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

    // Clicking a building selects it; clicking open ground starts/reroutes a
    // real-time walk.
    if (clicked) {
        if (hoverBuilding != nullptr) {
            selectedBuildingId = hoverBuilding->id;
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

    ImGui::TextDisabled("Wheel: zoom  |  Right-drag: pan  |  WASD/arrows: walk  |  Esc: stop");
    ImGui::TextDisabled("Gold: you  |  Blue: named townsfolk  |  Grey: residents  |  %s view",
        view_ == TownViewMode::Flat ? "flat" : "isometric");
    ImGui::Separator();
    if (const auto* selected = findBuilding(town, selectedBuildingId)) {
        ImGui::TextColored(tokens::Gold500, "%s", selected->name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("| %s | open %d-%d", selected->serviceType.c_str(),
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
        }
        ImGui::SameLine();
        if (ImGui::Button("Enter")) {
            core::Command command;
            command.type = core::CommandType::EnterBuilding;
            command.targetId = selected->id;
            session.setStatus(session.execute(command).message);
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
    } else {
        ImGui::TextDisabled("Click a building on the map to inspect it.");
    }

    endPanel();
}

} // namespace terra::ui
