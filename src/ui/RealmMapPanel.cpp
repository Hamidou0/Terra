#include "RealmMapPanel.h"

#include "Theme.h"
#include "components/Widgets.h"
#include "theme/Assets.h"
#include "theme/Tokens.h"
#include "visuals/BiomeLook.h"
#include "visuals/Visuals.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace terra::ui {
namespace {

ImVec2 toIm(TownPoint point) { return ImVec2(point.x, point.y); }

struct BiomePalette {
    ImU32 base;
    ImU32 accent;
};

BiomePalette biomePalette(const std::string& biomeId, const std::string& family) {
    if (biomeId == "town") return {IM_COL32(96, 88, 74, 255), IM_COL32(214, 190, 140, 255)};
    if (biomeId == "mirror_lake" || biomeId == "reed_marsh" || biomeId == "underground_river")
        return {IM_COL32(44, 82, 104, 255), IM_COL32(120, 190, 214, 255)};
    if (biomeId == "obsidian_caldera" || biomeId == "magma_chamber" ||
        biomeId == "cinder_forest" || biomeId == "demon_forge")
        return {IM_COL32(78, 38, 32, 255), IM_COL32(224, 108, 62, 255)};
    if (biomeId == "geyser_basin" || biomeId == "salt_flats" || biomeId == "singing_dunes")
        return {IM_COL32(104, 96, 68, 255), IM_COL32(220, 206, 160, 255)};
    if (biomeId == "thunder_crest" || biomeId == "cloud_terrace" ||
        biomeId == "floating_isles" || biomeId == "moonlit_summit" ||
        biomeId == "aurora_ridge" || biomeId == "sky_shrine" ||
        biomeId == "moonwell_glade")
        return {IM_COL32(56, 66, 92, 255), IM_COL32(160, 190, 236, 255)};
    if (biomeId == "meteor_scar" || biomeId == "time_lost_ruins" ||
        biomeId == "dream_mist" || biomeId == "crystal_flats")
        return {IM_COL32(64, 54, 92, 255), IM_COL32(180, 150, 226, 255)};
    if (biomeId == "bone_fields" || biomeId == "ashen_battlefield" ||
        biomeId == "blood_marsh")
        return {IM_COL32(62, 58, 54, 255), IM_COL32(158, 150, 136, 255)};
    if (biomeId == "mountain_pass" || biomeId == "petrified_forest" ||
        biomeId == "crystal_cavern" || biomeId == "abandoned_mine")
        return {IM_COL32(84, 82, 74, 255), IM_COL32(186, 180, 158, 255)};
    if (family == "cave") return {IM_COL32(52, 50, 52, 255), IM_COL32(150, 146, 150, 255)};
    if (family == "peak") return {IM_COL32(78, 82, 88, 255), IM_COL32(198, 206, 214, 255)};
    if (family == "volcanic") return {IM_COL32(86, 52, 38, 255), IM_COL32(226, 132, 78, 255)};
    return {IM_COL32(54, 84, 58, 255), IM_COL32(150, 196, 140, 255)};
}

// Maps a biome hazard keyword onto a generated overlay texture. Hazards
// without a matching overlay keep the plain red tint.
const char* hazardOverlayId(const std::string& hazard) {
    if (hazard == "lava" || hazard == "heat") return "lava";
    if (hazard == "mud") return "mud";
    if (hazard == "void" || hazard == "curse") return "void";
    if (hazard == "cold") return "snow";
    if (hazard == "drown") return "water";
    if (hazard == "crystal_shards") return "crystal";
    if (hazard == "smoke") return "ash";
    return "";
}

ImU32 shade(ImU32 color, float factor, int alpha = 255) {
    const int r = static_cast<int>(((color >> IM_COL32_R_SHIFT) & 0xFF) * factor);
    const int g = static_cast<int>(((color >> IM_COL32_G_SHIFT) & 0xFF) * factor);
    const int b = static_cast<int>(((color >> IM_COL32_B_SHIFT) & 0xFF) * factor);
    return IM_COL32(std::clamp(r, 0, 255), std::clamp(g, 0, 255),
        std::clamp(b, 0, 255), alpha);
}

ImU32 nodeColor(const app::GameSession::TravelMapNode& node) {
    if (node.kind == "town") {
        if (node.tint == 1) return IM_COL32(90, 180, 110, 255);
        if (node.tint == 2) return IM_COL32(210, 90, 80, 255);
        if (node.tint == 3) return IM_COL32(220, 165, 70, 255);
        return IM_COL32(174, 190, 212, 255);
    }
    if (node.kind == "site") return IM_COL32(215, 175, 70, 255);
    if (!node.discovered) return IM_COL32(110, 115, 110, 190);
    return IM_COL32(120, 180, 150, 255);
}

std::string cellSummary(const app::GameSession& session, int x, int y) {
    const auto* cell = session.worldCellAt(x, y);
    if (cell == nullptr) return "Unknown ground";
    if (cell->biomeId == "town") return "Settlement streets";
    if (const auto* biome = session.data().biome(cell->biomeId))
        return biome->name;
    return cell->biomeId;
}

} // namespace

void RealmMapPanel::draw(app::GameSession& session, float width, float height,
                         const Assets* assets) {
    assets_ = assets;
    const float inspectorWidth = std::min(360.0f * uiScale(), width * 0.36f);
    if (ImGui::BeginTable("##realm-layout", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Atlas", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Inspector", ImGuiTableColumnFlags_WidthFixed,
            inspectorWidth);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        drawMap(session, width - inspectorWidth - 12.0f, height);
        ImGui::TableNextColumn();
        drawInspector(session);
        ImGui::EndTable();
    }
}

void RealmMapPanel::ensureTextureCache(const systems::WorldRegion& region,
                                       const registry::GameDataRegistry& data,
                                       const std::string& townId) {
    if (textureCacheTownId_ == townId && textureCacheAssets_ == assets_ &&
        textureCacheWidth_ == region.width &&
        textureCacheHeight_ == region.height &&
        cellTextures_.size() ==
            static_cast<std::size_t>(std::max(0, region.width * region.height)))
        return;
    cellTextures_.assign(
        static_cast<std::size_t>(std::max(0, region.width * region.height)),
        CellTextureCache{});
    for (int y = 0; y < region.height; ++y) {
        for (int x = 0; x < region.width; ++x) {
            const auto* cell = region.cell(x, y);
            if (cell == nullptr) continue;
            const std::size_t index =
                static_cast<std::size_t>(y * region.width + x);
            if (index >= cellTextures_.size()) continue;
            CellTextureCache& entry = cellTextures_[index];
            const std::string family = [&]() {
                const auto* biome = data.biome(cell->biomeId);
                return biome != nullptr ? biome->family : std::string{};
            }();
            entry.paletteBase = biomePalette(cell->biomeId, family).base;
            entry.name = visuals::biomeTextureName(
                cell->biomeId, static_cast<unsigned>(x * 131 + y * 17));
            entry.texture =
                assets_ != nullptr ? assets_->texture(entry.name.c_str()) : 0;
            entry.mirrorU = visuals::hash01(entry.name, 3u) > 0.5f;
            entry.mirrorV = visuals::hash01(entry.name, 5u) > 0.5f;
            entry.diamond = assets_ != nullptr && assets_->diamond(entry.name.c_str());
            if (const char* overlayId = hazardOverlayId(cell->primaryHazard());
                overlayId[0] != '\0') {
                const std::string overlayName = visuals::overlayTextureName(
                    overlayId, static_cast<unsigned>(x * 131 + y * 17));
                entry.hazardTexture =
                    assets_ != nullptr ? assets_->texture(overlayName.c_str()) : 0;
            }
        }
    }
    groundOrder_.clear();
    groundOrder_.reserve(cellTextures_.size());
    for (std::size_t i = 0; i < cellTextures_.size(); ++i)
        groundOrder_.push_back(static_cast<int>(i));
    std::stable_sort(groundOrder_.begin(), groundOrder_.end(),
        [this](int a, int b) {
            return reinterpret_cast<std::uintptr_t>(
                       cellTextures_[static_cast<std::size_t>(a)].texture) <
                reinterpret_cast<std::uintptr_t>(
                       cellTextures_[static_cast<std::size_t>(b)].texture);
        });
    textureCacheTownId_ = townId;
    textureCacheAssets_ = assets_;
    textureCacheWidth_ = region.width;
    textureCacheHeight_ = region.height;
}

void RealmMapPanel::drawMap(app::GameSession& session, float width, float height) {
    const auto nodes = session.travelMapNodes();
    const auto& region = session.worldRegion();
    ImGui::BeginChild("##realm-map", ImVec2(width, std::max(300.0f, height - 6.0f)),
        ImGuiChildFlags_Borders);
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const ImVec2 canvasSize(std::max(1.0f, available.x), std::max(1.0f, available.y));
    ImGui::InvisibleButton("##realm-canvas", canvasSize,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    projection_.mode = TownViewMode::Isometric;
    projection_.tileWidth = 52.0f;
    projection_.tileHeight = 26.0f;
    const float mapWorldWidth = static_cast<float>(
        app::GameSession::MapGridCols + app::GameSession::MapGridRows) *
        projection_.tileWidth * 0.5f;
    const float mapWorldHeight = static_cast<float>(
        app::GameSession::MapGridCols + app::GameSession::MapGridRows) *
        projection_.tileHeight * 0.5f;
    if (fitPending_) {
        zoom_ = std::clamp(std::min(
            (canvasSize.x - 30.0f) / std::max(1.0f, mapWorldWidth),
            (canvasSize.y - 30.0f) / std::max(1.0f, mapWorldHeight)),
            0.35f, 1.8f);
        pan_ = {canvasSize.x * 0.5f, 18.0f * zoom_};
        fitPending_ = false;
    }
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
        // Seamless cursor-anchored zoom: keep the terrain under the pointer
        // fixed while scaling, matching the town map camera.
        projection_.origin = {canvasPos.x, canvasPos.y};
        projection_.pan = pan_;
        projection_.zoom = zoom_;
        const TownPoint before = projection_.screenToWorld(
            {ImGui::GetIO().MousePos.x, ImGui::GetIO().MousePos.y});
        zoom_ = std::clamp(zoom_ * std::pow(1.15f, ImGui::GetIO().MouseWheel),
            0.35f, 2.2f);
        pan_.x = (ImGui::GetIO().MousePos.x - canvasPos.x) - before.x * zoom_;
        pan_.y = (ImGui::GetIO().MousePos.y - canvasPos.y) - before.y * zoom_;
    }
    if (hovered && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle) ||
            ImGui::IsMouseDragging(ImGuiMouseButton_Right))) {
        pan_.x += ImGui::GetIO().MouseDelta.x;
        pan_.y += ImGui::GetIO().MouseDelta.y;
    }
    projection_.origin = {canvasPos.x, canvasPos.y};
    projection_.pan = pan_;
    projection_.zoom = zoom_;

    draw->AddRectFilled(canvasPos,
        ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
        IM_COL32(14, 18, 18, 255), 6.0f);

    double maxQi = 0.0001;
    for (const auto& cell : region.cells)
        if (cell.inRegion) maxQi = std::max(maxQi, cell.qi);
    ensureTextureCache(region, session.data(), session.state().worldRegionTownId);

    const ImVec2 mouse = ImGui::GetIO().MousePos;
    struct CellHit {
        int x{-1};
        int y{-1};
        float distance{1.0e9f};
    } hoveredCell;

    // Pass 1: ground only, grouped by texture. Textured cells draw opaque
    // with the Qi/unwalkable shading folded into the tint; the palette fill
    // remains only for missing textures and out-of-region cells.
    if (region.width > 0) {
        for (int cellIndex : groundOrder_) {
            const int cellX = cellIndex % region.width;
            const int cellY = cellIndex / region.width;
            const auto* cell = region.cell(cellX, cellY);
            if (cell == nullptr) continue;
            TownPoint quad[4];
            projection_.cellQuadScreen(cellX, cellY, quad);
            {
                float minX = quad[0].x, maxX = quad[0].x;
                float minY = quad[0].y, maxY = quad[0].y;
                for (int i = 1; i < 4; ++i) {
                    minX = std::min(minX, quad[i].x);
                    maxX = std::max(maxX, quad[i].x);
                    minY = std::min(minY, quad[i].y);
                    maxY = std::max(maxY, quad[i].y);
                }
                if (maxX < canvasPos.x || minX > canvasPos.x + canvasSize.x ||
                    maxY < canvasPos.y || minY > canvasPos.y + canvasSize.y)
                    continue;
            }
            if (!cell->inRegion) {
                draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), IM_COL32(20, 24, 22, 255));
                continue;
            }
            const CellTextureCache* cached =
                static_cast<std::size_t>(cellIndex) < cellTextures_.size()
                    ? &cellTextures_[static_cast<std::size_t>(cellIndex)]
                    : nullptr;
            float factor = 1.0f;
            if (qiOverlay_)
                factor = 0.62f + 0.55f * static_cast<float>(cell->qi / maxQi);
            if (!cell->walkable) factor *= 0.55f;
            if (assets_ != nullptr && textures_ && cached != nullptr &&
                cached->texture != 0) {
                const float u0 = cached->mirrorU ? 1.0f : 0.0f;
                const float v0 = cached->mirrorV ? 1.0f : 0.0f;
                const int grey = std::clamp(static_cast<int>(255.0f * factor), 0, 255);
                const ImVec2 uvTop = cached->diamond
                    ? ImVec2(0.5f, v0)
                    : ImVec2(u0, v0);
                const ImVec2 uvRight = cached->diamond
                    ? ImVec2(1.0f - u0, 0.5f)
                    : ImVec2(1.0f - u0, v0);
                const ImVec2 uvBottom = cached->diamond
                    ? ImVec2(0.5f, 1.0f - v0)
                    : ImVec2(1.0f - u0, 1.0f - v0);
                const ImVec2 uvLeft = cached->diamond
                    ? ImVec2(u0, 0.5f)
                    : ImVec2(u0, 1.0f - v0);
                draw->AddImageQuad(cached->texture, toIm(quad[0]), toIm(quad[1]),
                    toIm(quad[2]), toIm(quad[3]),
                    uvTop, uvRight, uvBottom, uvLeft,
                    IM_COL32(grey, grey, grey, 255));
            } else {
                const ImU32 base = cached != nullptr ? cached->paletteBase
                    : biomePalette(cell->biomeId, [&]() {
                          const auto* biome = session.data().biome(cell->biomeId);
                          return biome != nullptr ? biome->family : std::string{};
                      }()).base;
                draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), shade(base, factor));
            }
        }
    }

    // Pass 2: hazard tints, diagonals, outlines, and layer marks.
    for (int y = 0; y < region.height; ++y) {
        for (int x = 0; x < region.width; ++x) {
            const auto* cell = region.cell(x, y);
            if (cell == nullptr) continue;
            TownPoint quad[4];
            projection_.cellQuadScreen(x, y, quad);
            {
                float minX = quad[0].x, maxX = quad[0].x;
                float minY = quad[0].y, maxY = quad[0].y;
                for (int i = 1; i < 4; ++i) {
                    minX = std::min(minX, quad[i].x);
                    maxX = std::max(maxX, quad[i].x);
                    minY = std::min(minY, quad[i].y);
                    maxY = std::max(maxY, quad[i].y);
                }
                if (maxX < canvasPos.x || minX > canvasPos.x + canvasSize.x ||
                    maxY < canvasPos.y || minY > canvasPos.y + canvasSize.y)
                    continue;
            }
            ImVec2 center = toIm(projection_.cellCenterScreen(x, y));
            const std::size_t cellIndex =
                static_cast<std::size_t>(y * region.width + x);
            const CellTextureCache* cached =
                cellIndex < cellTextures_.size() ? &cellTextures_[cellIndex] : nullptr;
            if (!cell->inRegion) {
                draw->AddQuad(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), IM_COL32(40, 46, 40, 120), 1.0f);
                continue;
            }
            if (cell->hazards.empty()) {
                if (((x + y) & 1) == 0)
                    draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                        toIm(quad[3]), IM_COL32(0, 0, 0, 14));
            } else {
                draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), IM_COL32(150, 40, 30, 40));
                if (assets_ != nullptr && textures_ && cached != nullptr &&
                    cached->hazardTexture != 0) {
                    draw->AddImageQuad(cached->hazardTexture, toIm(quad[0]),
                        toIm(quad[1]), toIm(quad[2]), toIm(quad[3]),
                        ImVec2(0.0f, 0.0f), ImVec2(1.0f, 0.0f),
                        ImVec2(1.0f, 1.0f), ImVec2(0.0f, 1.0f),
                        IM_COL32(255, 255, 255, 150));
                }
            }
            if (!cell->walkable) {
                draw->AddLine(toIm(quad[0]), toIm(quad[2]),
                    IM_COL32(10, 12, 12, 80), 1.0f);
                draw->AddLine(toIm(quad[1]), toIm(quad[3]),
                    IM_COL32(10, 12, 12, 80), 1.0f);
            }
            draw->AddQuad(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                toIm(quad[3]), IM_COL32(20, 26, 22, 70), 1.0f);

            // Layer marks: caves and peak trails.
            if (cell->caveAccess)
                draw->AddCircleFilled(ImVec2(center.x - 6.0f * zoom_,
                    center.y + 4.0f * zoom_), 2.4f * zoom_,
                    IM_COL32(52, 46, 44, 220), 10);
            if (cell->peakAccess)
                draw->AddTriangleFilled(
                    ImVec2(center.x + 4.0f * zoom_, center.y + 5.0f * zoom_),
                    ImVec2(center.x + 11.0f * zoom_, center.y + 5.0f * zoom_),
                    ImVec2(center.x + 7.5f * zoom_, center.y - 3.0f * zoom_),
                    IM_COL32(206, 214, 222, 200));

            const float distance = std::hypot(mouse.x - center.x, mouse.y - center.y);
            if (hovered && distance < 16.0f * zoom_ && distance < hoveredCell.distance)
                hoveredCell = {x, y, distance};
        }
    }

    // Town/location glyphs only for anchors inside this region.
    const app::GameSession::TravelMapNode* hoveredNode = nullptr;
    float bestDistance = 1.0e9f;
    const double now = ImGui::GetTime();
    for (const auto& node : nodes) {
        const auto* cell = region.cell(node.gridX, node.gridY);
        if (cell == nullptr || !cell->inRegion) continue;
        const TownPoint center = projection_.cellCenterScreen(node.gridX, node.gridY);
        const ImVec2 pos = toIm(center);
        const bool isTown = node.kind == "town";
        const float radius = (isTown ? 11.0f : 6.0f) * zoom_;
        const ImU32 color = nodeColor(node);
        if (isTown) {
            draw->AddCircleFilled(pos, radius, color);
            draw->AddCircle(pos, radius, IM_COL32(18, 22, 20, 220), 24, 1.5f);
        } else if (node.kind == "site") {
            draw->AddQuadFilled(ImVec2(pos.x, pos.y - radius),
                ImVec2(pos.x + radius, pos.y), ImVec2(pos.x, pos.y + radius),
                ImVec2(pos.x - radius, pos.y), color);
        } else {
            draw->AddCircleFilled(pos, radius * 0.8f, color);
        }
        if (isTown || zoom_ >= 0.9f) {
            draw->AddText(ImVec2(pos.x + radius + 4.0f, pos.y - 7.0f),
                isTown ? IM_COL32(235, 230, 215, 255)
                       : IM_COL32(170, 176, 168, 220),
                node.label.c_str());
        }
        const float distance = std::hypot(mouse.x - pos.x, mouse.y - pos.y);
        if (hovered && distance < std::max(radius * 2.4f, 10.0f) &&
            distance < bestDistance) {
            bestDistance = distance;
            hoveredNode = &node;
        }
    }

    // Player marker.
    {
        const auto* cell = session.worldCellAt(session.state().worldGridX,
            session.state().worldGridY);
        if (cell != nullptr && cell->inRegion && !session.state().inLocalArea) {
            const ImVec2 pos = toIm(projection_.cellCenterScreen(
                session.state().worldGridX, session.state().worldGridY));
            const float pulse = 2.0f + static_cast<float>(std::sin(now * 2.0)) * 1.5f;
            draw->AddCircle(pos, 9.0f * zoom_ + pulse,
                IM_COL32(232, 184, 75, 220), 24, 1.6f);
            draw->AddTriangleFilled(ImVec2(pos.x, pos.y - 7.0f * zoom_),
                ImVec2(pos.x - 5.0f * zoom_, pos.y + 4.0f * zoom_),
                ImVec2(pos.x + 5.0f * zoom_, pos.y + 4.0f * zoom_),
                IM_COL32(240, 214, 130, 255));
        }
    }

    // Auto-path preview: highlight hazardous cells along the chosen route.
    if (selectedX_ >= 0 && selectedY_ >= 0 &&
        (session.state().worldGridX != selectedX_ ||
         session.state().worldGridY != selectedY_)) {
        const systems::GridPoint from{session.state().worldGridX,
            session.state().worldGridY};
        const systems::GridPoint to{selectedX_, selectedY_};
        const auto* fromCell = region.cell(from.x, from.y);
        const bool crossRegion = fromCell == nullptr || !fromCell->inRegion ||
            fromCell->townId != region.townId;
        std::vector<systems::GridPoint> previewPath;
        const bool ok = crossRegion
            ? systems::WorldRegionEngine::pathAcross(region, from, to,
                previewPath, avoidHazards_,
                session.balance().hazard.hazardPathPenalty)
            : systems::WorldRegionEngine::path(region, from, to, previewPath,
                avoidHazards_, session.balance().hazard.hazardPathPenalty);
        if (ok) {
            for (std::size_t i = 1; i < previewPath.size(); ++i) {
                const auto* step = region.cell(previewPath[i].x,
                    previewPath[i].y);
                if (step == nullptr || step->hazards.empty()) continue;
                TownPoint quad[4];
                projection_.cellQuadScreen(previewPath[i].x,
                    previewPath[i].y, quad);
                draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]),
                    toIm(quad[2]), toIm(quad[3]), IM_COL32(214, 72, 48, 96));
                draw->AddQuad(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), IM_COL32(255, 138, 96, 235), 1.8f);
            }
        }
    }

    // Selected cell ring.
    if (selectedX_ >= 0 && selectedY_ >= 0) {
        TownPoint quad[4];
        projection_.cellQuadScreen(selectedX_, selectedY_, quad);
        draw->AddQuad(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]), toIm(quad[3]),
            IM_COL32(232, 184, 75, 255), 2.0f);
    }

    {
        const ImVec2 compass(canvasPos.x + canvasSize.x - 30.0f,
            canvasPos.y + 30.0f);
        const ImU32 gold = IM_COL32(196, 164, 96, 200);
        draw->AddCircle(compass, 17.0f, gold, 24, 1.2f);
        draw->AddTriangleFilled(ImVec2(compass.x, compass.y - 12.0f),
            ImVec2(compass.x - 4.5f, compass.y + 3.0f),
            ImVec2(compass.x + 4.5f, compass.y + 3.0f), gold);
        draw->AddText(ImVec2(compass.x - 4.0f, compass.y + 3.0f),
            IM_COL32(214, 190, 140, 220), "N");
    }

    if (hoveredNode != nullptr) {
        ImGui::BeginTooltip();
        ImGui::Text("%s", hoveredNode->label.c_str());
        ImGui::TextDisabled("%s", hoveredNode->kind.c_str());
        ImGui::EndTooltip();
    } else if (hoveredCell.x >= 0) {
        const auto* cell = region.cell(hoveredCell.x, hoveredCell.y);
        if (cell != nullptr) {
            ImGui::BeginTooltip();
            ImGui::Text("%s", cellSummary(session, hoveredCell.x, hoveredCell.y).c_str());
            ImGui::TextDisabled("Qi %.2f | %dm on foot", cell->qi,
                static_cast<int>(std::lround(cell->travelMinutes)));
            if (!cell->walkable) ImGui::TextDisabled("Impassable");
            if (!cell->hazards.empty()) {
                std::string hazardNames;
                for (const auto& hazard : cell->hazards) {
                    if (!hazardNames.empty()) hazardNames += ", ";
                    hazardNames += hazard.id + " (" + std::to_string(
                        static_cast<int>(std::lround(hazard.intensity * 10.0)) / 10.0) + ")"
                        ;
                }
                ImGui::TextDisabled("Hazard: %s", hazardNames.c_str());
            }
            ImGui::EndTooltip();
        }
    }

    if (clicked) {
        // Every drawn glyph sits on a region cell; selecting the cell keeps the
        // inspector on the walk/enter actions instead of long-distance travel.
        if (hoveredNode != nullptr) {
            selectedX_ = hoveredNode->gridX;
            selectedY_ = hoveredNode->gridY;
        } else if (hoveredCell.x >= 0) {
            selectedX_ = hoveredCell.x;
            selectedY_ = hoveredCell.y;
        }
    }

    ImGui::TextDisabled("Wheel: zoom | middle-drag: pan | click ground for region detail");
    ImGui::SameLine();
    ImGui::Checkbox("Qi overlay##realm", &qiOverlay_);
    ImGui::SameLine();
    ImGui::Checkbox("Textures##realm", &textures_);
    ImGui::SameLine();
    ImGui::Checkbox("Avoid hazards##realm-map", &avoidHazards_);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Auto-path weighs hazardous cells and prefers safe detours.");
    ImGui::EndChild();
}

void RealmMapPanel::drawInspector(app::GameSession& session) {
    ImGui::BeginChild("##realm-inspector", ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    if (assets_ != nullptr)
        ImGui::TextDisabled("%d world textures loaded",
            static_cast<int>(assets_->textureCount()));
    const auto& state = session.state();
    const auto& region = session.worldRegion();

    if (selectedX_ < 0 || selectedY_ < 0) {
        ImGui::TextDisabled("Select a region cell to inspect its Qi, biome, and cost.");
        ImGui::Separator();
        ImGui::TextDisabled("The atlas covers the land nearest %s. Cells beyond its "
            "border belong to other regions: travel there by road.", region.townId.c_str());
        ImGui::EndChild();
        return;
    }

    const auto* cell = region.cell(selectedX_, selectedY_);
    if (cell == nullptr || !cell->inRegion) {
        ImGui::TextDisabled("Beyond this region's border.");
        ImGui::TextDisabled("Cross-region travel uses the Routes drawer.");
        ImGui::EndChild();
        return;
    }

    ImGui::TextColored(tokens::Gold500, "%s",
        cellSummary(session, selectedX_, selectedY_).c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| (%d, %d)", selectedX_, selectedY_);
    if (cell->hasTown) {
        ImGui::TextDisabled("Town ground: streets, buildings, and people.");
    }
    ImGui::Text("Qi %.2f", cell->qi);
    if (!cell->elements.empty()) {
        std::string elements;
        for (const auto& [id, weight] : cell->elements) {
            if (!elements.empty()) elements += ", ";
            elements += id + " " + std::to_string(
                static_cast<int>(std::lround(weight * 10.0)) / 10.0);
        }
        ImGui::TextDisabled("Elements: %s", elements.c_str());
    }
    ImGui::TextDisabled("Travel: %dm on foot", cell->travelMinutes);
    if (!cell->walkable) ImGui::TextColored(tokens::Cinnabar, "Impassable terrain");
    if (!cell->hazards.empty()) {
        std::string hazardNames;
        for (const auto& hazard : cell->hazards) {
            if (!hazardNames.empty()) hazardNames += ", ";
            hazardNames += hazard.id + " (" + std::to_string(
                static_cast<int>(std::lround(hazard.intensity * 10.0)) / 10.0) + ")"
                ;
        }
        ImGui::TextColored(tokens::Cinnabar, "Hazards: %s", hazardNames.c_str());
        const auto* method = session.activeMethodDefinition();
        const auto estimates = session.estimateHazards(cell->hazards, cell->qi);
        for (const auto& estimate : estimates) {
            if (estimate.burnPerTick > 0.0 || estimate.toxinPerTick > 0.0)
                ImGui::TextDisabled(
                    "  %s /10m (est. total): burn %.2f, toxin %.2f%s",
                    estimate.id.c_str(), estimate.burnPerTick,
                    estimate.toxinPerTick,
                    estimate.resistance > 0.0 ? " (resisted)" : "");
            if (method != nullptr && estimate.affinity != 1.0)
                ImGui::TextDisabled("  %s affinity x%.2f%s", method->name.c_str(),
                    estimate.affinity,
                    estimate.affinity > 1.0 ? " (favoured training)" : " (disliked)");
        }
    }
    if (cell->caveAccess) ImGui::TextDisabled("A cave mouth opens here.");
    if (cell->peakAccess) ImGui::TextDisabled("A peak trail climbs from here.");
    if (!cell->locationId.empty()) {
        if (const auto* location = session.data().location(cell->locationId))
            ImGui::TextDisabled("Place: %s", location->name.c_str());
    }

    const bool here = state.worldGridX == selectedX_ && state.worldGridY == selectedY_ &&
        !state.inLocalArea && state.currentLocationId.empty();
    const bool atCell = state.worldGridX == selectedX_ &&
        state.worldGridY == selectedY_;
    ImGui::Checkbox("Avoid hazards on auto-path##realm-avoid", &avoidHazards_);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Auto-path weighs hazardous cells and prefers safe detours; hazardous destinations stay reachable.");
    {
        const systems::GridPoint from{state.worldGridX, state.worldGridY};
        const systems::GridPoint to{selectedX_, selectedY_};
        const auto* fromCell = region.cell(from.x, from.y);
        const bool crossRegion = fromCell == nullptr || !fromCell->inRegion ||
            fromCell->townId != region.townId;
        std::vector<systems::GridPoint> previewPath;
        const bool previewOk = crossRegion
            ? systems::WorldRegionEngine::pathAcross(region, from, to, previewPath,
                avoidHazards_, session.balance().hazard.hazardPathPenalty)
            : systems::WorldRegionEngine::path(region, from, to, previewPath,
                avoidHazards_, session.balance().hazard.hazardPathPenalty);
        if (previewOk && !atCell) {
            int hazardCells = 0;
            for (std::size_t i = 1; i < previewPath.size(); ++i) {
                const auto* step = region.cell(previewPath[i].x, previewPath[i].y);
                if (step != nullptr && !step->hazards.empty()) ++hazardCells;
            }
            if (hazardCells > 0)
                ImGui::TextColored(tokens::Cinnabar,
                    "Route preview: %d hazard cell%s (auto-path %s).",
                    hazardCells, hazardCells == 1 ? "" : "s",
                    avoidHazards_ ? "on" : "off");
            else
                ImGui::TextDisabled("Route preview: avoids hazardous cells.");
        }
    }
    const bool canWalk = cell->walkable && !state.activity.active &&
        !state.transit.active;
    ImGui::BeginDisabled(!canWalk || atCell);
    if (ImGui::Button("Walk here##realm-walk", ImVec2(-1.0f, 0.0f))) {
        core::Command command;
        command.type = core::CommandType::WalkWorld;
        command.gridX = selectedX_;
        command.gridY = selectedY_;
        command.avoidHazards = avoidHazards_;
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();

    // Enter/return is available from inside either local wilderness kind:
    // at the town cell it returns to town, at a wilderness cell it enters
    // (WalkWorld above implicitly leaves the current local map first).
    std::string enterLabel;
    bool canEnter = false;
    bool enterReturnsToTown = false;
    if (here) {
        enterLabel = cell->hasTown ? "In town##realm-enter"
                                   : "Enter local wilderness##realm-enter";
        canEnter = !cell->hasTown && !state.activity.active &&
            !state.transit.active;
    } else if (atCell && cell->hasTown) {
        enterLabel = "Return to town##realm-enter";
        canEnter = !state.activity.active && !state.transit.active;
        enterReturnsToTown = true;
    } else if (atCell) {
        enterLabel = "You are inside this place##realm-enter";
    } else {
        enterLabel = cell->hasTown ? "Return to town##realm-enter"
                                   : "Enter local wilderness##realm-enter";
    }
    ImGui::BeginDisabled(!canEnter);
    if (ImGui::Button(enterLabel.c_str(), ImVec2(-1.0f, 0.0f))) {
        if (enterReturnsToTown) {
            if (state.inLocalArea) {
                core::Command leave;
                leave.type = core::CommandType::LeaveLocalArea;
                session.execute(leave);
            }
            if (!state.currentLocationId.empty()) {
                core::Command command;
                command.type = core::CommandType::LeaveLocation;
                session.setStatus(session.execute(command).message);
            } else {
                session.setStatus("You return to town.");
            }
        } else {
            core::Command command;
            command.type = core::CommandType::EnterWorldCell;
            session.setStatus(session.execute(command).message);
        }
    }
    ImGui::EndDisabled();
    if (!atCell && canWalk)
        ImGui::TextDisabled("Walking costs time and may draw travel encounters.");
    ImGui::Separator();
    ImGui::TextDisabled("Border cells belong to neighbouring regions; use Routes for distant travel.");
    ImGui::EndChild();
}

} // namespace terra::ui
