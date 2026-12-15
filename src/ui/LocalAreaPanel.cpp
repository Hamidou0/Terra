#include "LocalAreaPanel.h"

#include "NpcMarkerHit.h"
#include "Theme.h"
#include "components/Widgets.h"
#include "theme/Assets.h"
#include "theme/Tokens.h"
#include "visuals/BiomeLook.h"
#include "visuals/Visuals.h"

#include "systems/LocalAreaEngine.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace terra::ui {
namespace {

ImVec2 toIm(TownPoint point) { return ImVec2(point.x, point.y); }

ImU32 kindColor(systems::LocalCellKind kind) {
    switch (kind) {
    case systems::LocalCellKind::Grass: return IM_COL32(62, 92, 58, 255);
    case systems::LocalCellKind::Path: return IM_COL32(112, 100, 76, 255);
    case systems::LocalCellKind::Water: return IM_COL32(46, 86, 112, 255);
    case systems::LocalCellKind::Tree: return IM_COL32(34, 58, 38, 255);
    case systems::LocalCellKind::Rock: return IM_COL32(88, 88, 84, 255);
    case systems::LocalCellKind::Lava: return IM_COL32(196, 78, 38, 255);
    case systems::LocalCellKind::CaveFloor: return IM_COL32(60, 56, 52, 255);
    case systems::LocalCellKind::Mushroom: return IM_COL32(96, 72, 108, 255);
    case systems::LocalCellKind::Crystal: return IM_COL32(78, 118, 138, 255);
    case systems::LocalCellKind::Sand: return IM_COL32(140, 124, 88, 255);
    case systems::LocalCellKind::Snow: return IM_COL32(178, 186, 190, 255);
    case systems::LocalCellKind::Ash: return IM_COL32(74, 70, 66, 255);
    case systems::LocalCellKind::Bone: return IM_COL32(150, 144, 128, 255);
    case systems::LocalCellKind::Cloud: return IM_COL32(120, 134, 150, 255);
    case systems::LocalCellKind::Ruins: return IM_COL32(92, 86, 96, 255);
    case systems::LocalCellKind::Exit: return IM_COL32(150, 122, 60, 255);
    case systems::LocalCellKind::CaveMouth: return IM_COL32(32, 30, 30, 255);
    case systems::LocalCellKind::PeakTrail: return IM_COL32(150, 158, 168, 255);
    }
    return IM_COL32(62, 92, 58, 255);
}

const char* kindLabel(systems::LocalCellKind kind) {
    switch (kind) {
    case systems::LocalCellKind::Grass: return "grass";
    case systems::LocalCellKind::Path: return "trail";
    case systems::LocalCellKind::Water: return "water";
    case systems::LocalCellKind::Tree: return "trees";
    case systems::LocalCellKind::Rock: return "rock";
    case systems::LocalCellKind::Lava: return "lava";
    case systems::LocalCellKind::CaveFloor: return "cave floor";
    case systems::LocalCellKind::Mushroom: return "mushrooms";
    case systems::LocalCellKind::Crystal: return "crystals";
    case systems::LocalCellKind::Sand: return "sand";
    case systems::LocalCellKind::Snow: return "snow";
    case systems::LocalCellKind::Ash: return "ash";
    case systems::LocalCellKind::Bone: return "bones";
    case systems::LocalCellKind::Cloud: return "cloud";
    case systems::LocalCellKind::Ruins: return "ruins";
    case systems::LocalCellKind::Exit: return "trail head";
    case systems::LocalCellKind::CaveMouth: return "cave mouth";
    case systems::LocalCellKind::PeakTrail: return "peak trail";
    }
    return "ground";
}

// Terrain-kind texture id for a cell. Grass keeps the biome ground; every
// other kind has its own terrain_<id> tile set.
const char* localTerrainId(systems::LocalCellKind kind) {
    switch (kind) {
    case systems::LocalCellKind::Grass: return "";
    case systems::LocalCellKind::Path: return "path";
    case systems::LocalCellKind::Water: return "water";
    case systems::LocalCellKind::Tree: return "forest";
    case systems::LocalCellKind::Rock: return "rock";
    case systems::LocalCellKind::Lava: return "lava";
    case systems::LocalCellKind::CaveFloor: return "cave_floor";
    case systems::LocalCellKind::Mushroom: return "mushroom";
    case systems::LocalCellKind::Crystal: return "crystal";
    case systems::LocalCellKind::Sand: return "sand";
    case systems::LocalCellKind::Snow: return "snow";
    case systems::LocalCellKind::Ash: return "ash";
    case systems::LocalCellKind::Bone: return "bone";
    case systems::LocalCellKind::Cloud: return "cloud";
    case systems::LocalCellKind::Ruins: return "ruins";
    case systems::LocalCellKind::Exit: return "exit";
    case systems::LocalCellKind::CaveMouth: return "cave_mouth";
    case systems::LocalCellKind::PeakTrail: return "peak_trail";
    }
    return "";
}

// Draws one mirrored ground texture over a cell quad. Returns false when the
// texture is missing so the caller can fall back to another layer.
bool drawGroundQuad(ImDrawList* draw, ImTextureID texture,
                    const TownPoint quad[4], const std::string& textureName,
                    ImU32 tint, bool diamond = false) {
    if (texture == 0) return false;
    const bool mirrorU = visuals::hash01(textureName, 7u) > 0.5f;
    const bool mirrorV = visuals::hash01(textureName, 9u) > 0.5f;
    // Quad vertices are top/right/bottom/left. Diamond tiles sample the
    // inscribed diamond (edge-midpoint UVs); full-bleed tiles sample the
    // whole rectangle.
    const ImVec2 uvTop = diamond ? ImVec2(0.5f, mirrorV ? 1.0f : 0.0f)
                                 : ImVec2(mirrorU ? 1.0f : 0.0f, mirrorV ? 1.0f : 0.0f);
    const ImVec2 uvRight = diamond ? ImVec2(mirrorU ? 0.0f : 1.0f, 0.5f)
                                   : ImVec2(mirrorU ? 0.0f : 1.0f, mirrorV ? 1.0f : 0.0f);
    const ImVec2 uvBottom = diamond ? ImVec2(0.5f, mirrorV ? 0.0f : 1.0f)
                                    : ImVec2(mirrorU ? 0.0f : 1.0f, mirrorV ? 0.0f : 1.0f);
    const ImVec2 uvLeft = diamond ? ImVec2(mirrorU ? 1.0f : 0.0f, 0.5f)
                                  : ImVec2(mirrorU ? 1.0f : 0.0f, mirrorV ? 0.0f : 1.0f);
    draw->AddImageQuad(texture, toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
        toIm(quad[3]), uvTop, uvRight, uvBottom, uvLeft, tint);
    return true;
}

// Draws a transparent object sprite anchored at its foot point.
bool drawSpriteFooted(ImDrawList* draw, ImTextureID texture, ImVec2 feet,
                      float widthPx, float heightPx) {
    if (texture == 0) return false;
    draw->AddImage(texture,
        ImVec2(feet.x - widthPx * 0.5f, feet.y - heightPx),
        ImVec2(feet.x + widthPx * 0.5f, feet.y),
        ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
        IM_COL32(255, 255, 255, 255));
    return true;
}

std::size_t hashText(const std::string& text) {
    std::size_t value = 1469598103934665603ull;
    for (const unsigned char c : text) {
        value ^= c;
        value *= 1099511628211ull;
    }
    return value;
}

// Deterministic visitor placement: same NPC, same area, same cell until their
// simulated location changes.
systems::GridPoint visitorCell(const systems::LocalArea& area,
                               const std::string& npcId, int ordinal) {
    std::vector<systems::GridPoint> walkable;
    for (int y = 0; y < area.height; ++y)
        for (int x = 0; x < area.width; ++x)
            if (area.walkable(x, y)) walkable.push_back({x, y});
    if (walkable.empty()) return area.entrance;
    const std::size_t index = (hashText(npcId) + static_cast<std::size_t>(ordinal) * 7u) %
        walkable.size();
    return walkable[index];
}

} // namespace

systems::GridPoint LocalAreaPanel::playerCell() const {
    return walk_.state().committed;
}

void LocalAreaPanel::startWalkTo(app::GameSession& session,
                                 const systems::GridPoint& target) {
    if (session.state().activity.active || session.hasPendingBattle()) return;
    const auto& area = session.localArea();
    const systems::GridPoint from = playerCell();
    if (!area.walkable(from.x, from.y)) return;
    std::vector<systems::GridPoint> path;
    if (!systems::LocalAreaEngine::path(area, from, target, path)) return;
    if (path.size() < 2) return;
    walk_.start(std::move(path));
}

void LocalAreaPanel::ensureTextureCache(const systems::LocalArea& area) {
    if (textureCacheAreaId_ == area.id && textureCacheAssets_ == assets_ &&
        cellTextures_.size() == area.cells.size())
        return;
    cellTextures_.assign(area.cells.size(), CellTextureCache{});
    for (int y = 0; y < area.height; ++y) {
        for (int x = 0; x < area.width; ++x) {
            const auto* cell = area.cell(x, y);
            if (cell == nullptr) continue;
            const std::size_t index =
                static_cast<std::size_t>(y * area.width + x);
            if (index >= cellTextures_.size()) continue;
            const unsigned salt = static_cast<unsigned>(x * 97 + y * 31);
            CellTextureCache& entry = cellTextures_[index];
            entry.phase = visuals::hash01(area.id + ":" + std::to_string(x) +
                "," + std::to_string(y)) * 6.283185f;

            ImTextureID texture = 0;
            if (const char* terrainId = localTerrainId(cell->kind);
                terrainId[0] != '\0') {
                entry.name = visuals::terrainTextureName(
                    terrainId, area.biomeId, salt);
                texture = assets_ != nullptr ? assets_->texture(entry.name.c_str()) : 0;
                entry.tint = cell->walkable ? IM_COL32(255, 255, 255, 255)
                                            : IM_COL32(178, 178, 178, 255);
                if (texture == 0) {
                    const std::string overlayName =
                        visuals::overlayTextureName(terrainId, salt);
                    const ImTextureID overlay =
                        assets_ != nullptr ? assets_->texture(overlayName.c_str()) : 0;
                    if (overlay != 0) {
                        entry.name = overlayName;
                        texture = overlay;
                        entry.tint = cell->walkable ? IM_COL32(255, 255, 255, 255)
                                                    : IM_COL32(178, 178, 178, 255);
                    }
                }
            }
            if (texture == 0) {
                entry.name = visuals::biomeTextureName(area.biomeId, salt);
                texture = assets_ != nullptr ? assets_->texture(entry.name.c_str()) : 0;
            entry.tint = cell->walkable ? IM_COL32(255, 255, 255, 255)
                                        : IM_COL32(178, 178, 178, 255);
            }
            entry.texture = texture;
            entry.diamond = assets_ != nullptr && assets_->diamond(entry.name.c_str());

            const char* spriteId = "";
            switch (cell->kind) {
            case systems::LocalCellKind::Tree: {
                const float pick = visuals::hash01(area.biomeId, salt);
                spriteId = pick < 0.4f ? "tree_pine"
                    : pick < 0.8f ? "tree_broadleaf" : "tree_dead";
                break;
            }
            case systems::LocalCellKind::Rock: spriteId = "rock_cluster"; break;
            case systems::LocalCellKind::Crystal: spriteId = "crystal_cluster"; break;
            case systems::LocalCellKind::Mushroom: spriteId = "mushroom_cluster"; break;
            case systems::LocalCellKind::CaveMouth: spriteId = "cave_mouth"; break;
            case systems::LocalCellKind::PeakTrail: spriteId = "peak_marker"; break;
            default: break;
            }
            if (spriteId[0] != '\0') {
                const std::string spriteName =
                    visuals::spriteTextureName(spriteId, salt);
                entry.sprite =
                    assets_ != nullptr ? assets_->texture(spriteName.c_str()) : 0;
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
    textureCacheAreaId_ = area.id;
    textureCacheAssets_ = assets_;
}

void LocalAreaPanel::draw(app::GameSession& session, float width, float height,
                          const Assets* assets, std::string& openNpcId) {
    assets_ = assets;
    openNpcId.clear();
    pendingOpenNpcId_.clear();
    const auto& area = session.localArea();
    const std::string key = area.id;
    if (key != areaKey_) {
        areaKey_ = key;
        fitPending_ = true;
        selectedX_ = -1;
        selectedY_ = -1;
        // Authored-wilds model: seed the transient controller at the
        // player's persisted cell (the layer entrance when that cell is not
        // walkable here), so entering, layer switches, and load resume
        // exactly where the session says the player stands.
        systems::GridPoint startCell = area.entrance;
        if (area.walkable(session.state().localPlayerX,
                          session.state().localPlayerY))
            startCell = {session.state().localPlayerX,
                         session.state().localPlayerY};
        else
            session.setLocalPlayerCell(startCell.x, startCell.y);
        walk_.start({startCell});
        lastCommittedWalk_ = startCell;
    }

    // Floor the glide speed so high walk multipliers never make the marker
    // effectively teleport between cells (authored-wilds parity).
    const double secondsPerCell = std::max(0.12, 0.65 /
        std::max(0.1, session.townWalkSpeedMultiplier()));
    walk_.advance(ImGui::GetIO().DeltaTime, secondsPerCell);
    {
        const auto committed = walk_.state().committed;
        if (committed.x != lastCommittedWalk_.x ||
            committed.y != lastCommittedWalk_.y) {
            lastCommittedWalk_ = committed;
            const std::string encounter =
                session.commitLocalWalkCell(committed.x, committed.y);
            if (!encounter.empty()) {
                // Stop the glide at the encounter cell (a pending battle
                // may now block walking until it is resolved).
                systems::GridPoint stopCell =
                    area.walkable(committed.x, committed.y)
                        ? committed
                        : systems::GridPoint{session.state().localPlayerX,
                                             session.state().localPlayerY};
                if (!area.walkable(stopCell.x, stopCell.y))
                    stopCell = area.entrance;
                walk_.start({stopCell});
                lastCommittedWalk_ = stopCell;
                session.setStatus(encounter);
            }
        }
    }

    const auto* worldCell = session.currentWorldCell();
    ImGui::TextColored(tokens::Gold500, "%s", area.name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %s", area.layer.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %s", session.environmentSummary().c_str());

    ImGui::BeginDisabled(session.state().activity.active);
    if (ImGui::SmallButton("Exit wilderness##local-leave")) {
        core::Command command;
        command.type = core::CommandType::LeaveLocalArea;
        session.setStatus(session.execute(command).message);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!worldCell || !worldCell->caveAccess ||
        area.layer == "cave");
    if (ImGui::SmallButton(area.layer == "cave" ? "In the cave##local-cave"
                                                : "Descend##local-cave")) {
        core::Command command;
        command.type = core::CommandType::ChangeLocalLayer;
        command.customName = "cave";
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!worldCell || !worldCell->peakAccess ||
        area.layer == "peak");
    if (ImGui::SmallButton(area.layer == "peak" ? "On the peak##local-peak"
                                                : "Climb##local-peak")) {
        core::Command command;
        command.type = core::CommandType::ChangeLocalLayer;
        command.customName = "peak";
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(area.layer == "surface");
    if (ImGui::SmallButton("Surface##local-surface")) {
        core::Command command;
        command.type = core::CommandType::ChangeLocalLayer;
        command.customName = "surface";
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();

    ImGui::Separator();
    const float inspectorWidth = std::min(320.0f * uiScale(), width * 0.34f);
    if (ImGui::BeginTable("##local-layout", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Map", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Inspector", ImGuiTableColumnFlags_WidthFixed,
            inspectorWidth);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        drawMap(session, width - inspectorWidth - 12.0f, height);
        ImGui::TableNextColumn();
        drawInspector(session);
        ImGui::EndTable();
    }
    if (!pendingOpenNpcId_.empty()) openNpcId = pendingOpenNpcId_;
}

void LocalAreaPanel::drawMap(app::GameSession& session, float width, float height) {
    const auto& area = session.localArea();
    ensureTextureCache(area);
    ImGui::BeginChild("##local-map", ImVec2(width, std::max(260.0f, height - 6.0f)),
        ImGuiChildFlags_Borders);
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const ImVec2 canvasSize(std::max(1.0f, available.x), std::max(1.0f, available.y));
    ImGui::InvisibleButton("##local-canvas", canvasSize,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    projection_.mode = TownViewMode::Isometric;
    projection_.tileWidth = 64.0f;
    projection_.tileHeight = 32.0f;
    const float worldWidth = static_cast<float>(area.width + area.height) *
        projection_.tileWidth * 0.5f;
    const float worldHeight = static_cast<float>(area.width + area.height) *
        projection_.tileHeight * 0.5f;
    if (fitPending_) {
        zoom_ = std::clamp(std::min(
            (canvasSize.x - 40.0f) / std::max(1.0f, worldWidth),
            (canvasSize.y - 40.0f) / std::max(1.0f, worldHeight)),
            0.35f, 2.0f);
        pan_ = {canvasSize.x * 0.5f, 20.0f * zoom_};
        fitPending_ = false;
    }
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f)
        zoom_ = std::clamp(zoom_ + ImGui::GetIO().MouseWheel * 0.08f, 0.35f, 2.6f);
    if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        pan_.x += ImGui::GetIO().MouseDelta.x;
        pan_.y += ImGui::GetIO().MouseDelta.y;
    }
    projection_.origin = {canvasPos.x, canvasPos.y};
    projection_.pan = pan_;
    projection_.zoom = zoom_;

    draw->AddRectFilled(canvasPos,
        ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
        IM_COL32(12, 15, 14, 255), 6.0f);

    const ImVec2 mouse = ImGui::GetIO().MousePos;

    // Pass 1: ground only, grouped by texture (cached order). Textures are
    // opaque final-color tiles; the flat fill is only the missing-texture
    // fallback. Ground diamonds never overlap, so order is free here.
    if (area.width > 0) {
        for (int cellIndex : groundOrder_) {
            const int cellX = cellIndex % area.width;
            const int cellY = cellIndex / area.width;
            const auto* cell = area.cell(cellX, cellY);
            if (cell == nullptr) continue;
            TownPoint quad[4];
            projection_.cellQuadScreen(cellX, cellY, quad);
            {
                const float margin = 90.0f * zoom_;
                float minX = quad[0].x, maxX = quad[0].x;
                float minY = quad[0].y, maxY = quad[0].y;
                for (int i = 1; i < 4; ++i) {
                    minX = std::min(minX, quad[i].x);
                    maxX = std::max(maxX, quad[i].x);
                    minY = std::min(minY, quad[i].y);
                    maxY = std::max(maxY, quad[i].y);
                }
                if (maxX < canvasPos.x - margin ||
                    minX > canvasPos.x + canvasSize.x + margin ||
                    maxY < canvasPos.y - margin ||
                    minY > canvasPos.y + canvasSize.y + margin)
                    continue;
            }
            const CellTextureCache& cached =
                cellTextures_[static_cast<std::size_t>(cellIndex)];
            if (assets_ != nullptr && cached.texture != 0) {
                drawGroundQuad(draw, cached.texture, quad, cached.name, cached.tint,
                    cached.diamond);
            } else {
                ImU32 color = kindColor(cell->kind);
                if (!cell->walkable) color = IM_COL32(
                    static_cast<int>(((color >> IM_COL32_R_SHIFT) & 0xFF) * 0.7f),
                    static_cast<int>(((color >> IM_COL32_G_SHIFT) & 0xFF) * 0.7f),
                    static_cast<int>(((color >> IM_COL32_B_SHIFT) & 0xFF) * 0.7f), 255);
                draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), color);
            }
        }
    }

    // Pass 2: outlines, sprites, and animated features in painter's order.
    // Painter's order: far rows first so near tiles overlap correctly.
    const float clockTime = static_cast<float>(ImGui::GetTime());
    for (int sum = 0; sum <= area.width + area.height - 2; ++sum) {
        for (int x = 0; x < area.width; ++x) {
            const int y = sum - x;
            if (y < 0 || y >= area.height) continue;
            const auto* cell = area.cell(x, y);
            if (cell == nullptr) continue;
            TownPoint quad[4];
            projection_.cellQuadScreen(x, y, quad);
            {
                // Viewport culling (with margin for tall sprites above the
                // cell): off-screen cells build no vertices or commands.
                const float margin = 90.0f * zoom_;
                float minX = quad[0].x, maxX = quad[0].x;
                float minY = quad[0].y, maxY = quad[0].y;
                for (int i = 1; i < 4; ++i) {
                    minX = std::min(minX, quad[i].x);
                    maxX = std::max(maxX, quad[i].x);
                    minY = std::min(minY, quad[i].y);
                    maxY = std::max(maxY, quad[i].y);
                }
                if (maxX < canvasPos.x - margin ||
                    minX > canvasPos.x + canvasSize.x + margin ||
                    maxY < canvasPos.y - margin ||
                    minY > canvasPos.y + canvasSize.y + margin)
                    continue;
            }
            const ImVec2 center = toIm(projection_.cellCenterScreen(x, y));
            const std::size_t cellIndex =
                static_cast<std::size_t>(y * area.width + x);
            const CellTextureCache* cachedGround =
                cellIndex < cellTextures_.size() ? &cellTextures_[cellIndex] : nullptr;
            const float phase = cachedGround != nullptr ? cachedGround->phase : 0.0f;
            draw->AddQuad(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                toIm(quad[3]), IM_COL32(18, 22, 20, 70), 1.0f);

            const auto drawObjectSprite = [&](float widthPx, float heightPx) {
                return drawSpriteFooted(draw,
                    cachedGround != nullptr ? cachedGround->sprite : 0,
                    ImVec2(center.x, center.y + 6.0f * zoom_), widthPx, heightPx);
            };

            if (cell->kind == systems::LocalCellKind::Tree) {
                if (!drawObjectSprite(72.0f * zoom_, 72.0f * zoom_)) {
                    const float s = zoom_;
                    draw->AddTriangleFilled(
                        ImVec2(center.x - 7.0f * s, center.y + 6.0f * s),
                        ImVec2(center.x + 7.0f * s, center.y + 6.0f * s),
                        ImVec2(center.x, center.y - 14.0f * s),
                        IM_COL32(26, 46, 30, 235));
                    draw->AddRectFilled(ImVec2(center.x - 2.0f * s, center.y + 4.0f * s),
                        ImVec2(center.x + 2.0f * s, center.y + 10.0f * s),
                        IM_COL32(54, 42, 30, 235));
                }
            } else if (cell->kind == systems::LocalCellKind::Rock) {
                if (!drawObjectSprite(54.0f * zoom_, 54.0f * zoom_)) {
                    const float s = zoom_;
                    draw->AddTriangleFilled(
                        ImVec2(center.x - 12.0f * s, center.y + 7.0f * s),
                        ImVec2(center.x + 12.0f * s, center.y + 7.0f * s),
                        ImVec2(center.x + 1.0f * s, center.y - 12.0f * s),
                        IM_COL32(116, 112, 104, 240));
                }
            } else if (cell->kind == systems::LocalCellKind::Water) {
                const ImVec2 quadIm[4] = {toIm(quad[0]), toIm(quad[1]),
                    toIm(quad[2]), toIm(quad[3])};
                visuals::waterShimmer(draw, quadIm, clockTime, phase,
                    IM_COL32(190, 225, 255, 140));
            } else if (cell->kind == systems::LocalCellKind::Lava) {
                visuals::flame(draw, ImVec2(center.x, center.y + 7.0f * zoom_),
                    15.0f * zoom_, clockTime, phase, IM_COL32(230, 120, 50, 220),
                    IM_COL32(250, 180, 80, 230), IM_COL32(255, 235, 170, 240));
            } else if (cell->kind == systems::LocalCellKind::Crystal) {
                if (!drawObjectSprite(48.0f * zoom_, 48.0f * zoom_)) {
                    const float s = zoom_;
                    draw->AddTriangleFilled(
                        ImVec2(center.x, center.y - 13.0f * s),
                        ImVec2(center.x + 6.0f * s, center.y + 5.0f * s),
                        ImVec2(center.x - 6.0f * s, center.y + 5.0f * s),
                        IM_COL32(150, 220, 236, 220));
                }
            } else if (cell->kind == systems::LocalCellKind::Mushroom) {
                if (!drawObjectSprite(44.0f * zoom_, 44.0f * zoom_)) {
                    draw->AddEllipseFilled(ImVec2(center.x, center.y - 2.0f * zoom_),
                        ImVec2(7.0f * zoom_, 4.0f * zoom_),
                        IM_COL32(168, 120, 180, 220), 0.0f, 12);
                }
            } else if (cell->kind == systems::LocalCellKind::CaveMouth) {
                if (!drawObjectSprite(76.0f * zoom_, 72.0f * zoom_)) {
                    draw->AddEllipseFilled(ImVec2(center.x, center.y + 2.0f * zoom_),
                        ImVec2(11.0f * zoom_, 6.0f * zoom_),
                        IM_COL32(10, 10, 12, 255), 0.0f, 16);
                    draw->AddEllipse(ImVec2(center.x, center.y + 2.0f * zoom_),
                        ImVec2(11.0f * zoom_, 6.0f * zoom_),
                        IM_COL32(196, 168, 96, 180), 0.0f, 16, 1.2f);
                }
            } else if (cell->kind == systems::LocalCellKind::PeakTrail) {
                if (!drawObjectSprite(44.0f * zoom_, 44.0f * zoom_)) {
                    const float s = zoom_;
                    draw->AddTriangleFilled(
                        ImVec2(center.x - 10.0f * s, center.y + 6.0f * s),
                        ImVec2(center.x + 10.0f * s, center.y + 6.0f * s),
                        ImVec2(center.x + 1.0f * s, center.y - 16.0f * s),
                        IM_COL32(206, 214, 222, 230));
                }
            } else if (cell->kind == systems::LocalCellKind::Exit) {
                draw->AddCircle(center, 7.0f * zoom_,
                    IM_COL32(232, 196, 110, 230), 16, 1.4f);
            }

        }
    }

    // Resource props.
    for (const auto& prop : area.props) {
        const ImVec2 pos = toIm(projection_.cellCenterScreen(prop.x, prop.y));
        const float s = zoom_;
        const ImU32 color = prop.kind == "mine" ? IM_COL32(196, 174, 110, 240)
            : prop.kind == "fish" ? IM_COL32(120, 196, 220, 240)
            : prop.kind == "hive" ? IM_COL32(220, 170, 80, 240)
            : IM_COL32(150, 208, 130, 240);
        draw->AddQuadFilled(ImVec2(pos.x, pos.y - 6.0f * s),
            ImVec2(pos.x + 6.0f * s, pos.y), ImVec2(pos.x, pos.y + 6.0f * s),
            ImVec2(pos.x - 6.0f * s, pos.y), color);
        if (zoom_ >= 1.0f) {
            draw->AddText(ImVec2(pos.x + 8.0f * s, pos.y - 13.0f * s),
                IM_COL32(228, 222, 200, 230), prop.itemId.c_str());
        }
    }

    // Real simulated visitors.
    std::vector<NpcHitCandidate> npcHitCandidates;
    const auto visitors = session.localAreaVisitors();
    int ordinal = 0;
    for (const auto* npc : visitors) {
        const systems::GridPoint cell = visitorCell(area, npc->persistentId, ordinal++);
        const ImVec2 pos = toIm(projection_.cellCenterScreen(cell.x, cell.y));
        draw->AddCircleFilled(ImVec2(pos.x, pos.y - 4.0f * zoom_), 4.0f * zoom_,
            IM_COL32(214, 190, 130, 245), 12);
        draw->AddRectFilled(ImVec2(pos.x - 3.0f * zoom_, pos.y - 1.0f * zoom_),
            ImVec2(pos.x + 3.0f * zoom_, pos.y + 6.0f * zoom_),
            IM_COL32(150, 130, 96, 235));
        if (zoom_ >= 1.0f)
            draw->AddText(ImVec2(pos.x + 7.0f * zoom_, pos.y - 14.0f * zoom_),
                IM_COL32(232, 224, 200, 235), npc->character.name.c_str());
        npcHitCandidates.push_back(
            {ImVec2(pos.x, pos.y + 1.0f * zoom_),
             std::max(12.0f, 14.0f * zoom_), npc->persistentId,
             static_cast<int>(npcHitCandidates.size())});
    }
    // Real wild beasts (deterministic actors, attackable).
    if (assets_ != nullptr) {
        for (const auto& beast : session.wildBeastsAt(area.id)) {
            const ImVec2 pos =
                toIm(projection_.cellCenterScreen(beast.cell.x, beast.cell.y));
            if (drawSpriteFooted(draw, assets_->texture(beast.sprite.c_str()),
                    ImVec2(pos.x, pos.y + 6.0f * zoom_),
                    54.0f * zoom_, 54.0f * zoom_) &&
                zoom_ >= 1.0f)
                draw->AddText(ImVec2(pos.x + 7.0f * zoom_, pos.y - 14.0f * zoom_),
                    IM_COL32(232, 224, 200, 235), beast.name.c_str());
            npcHitCandidates.push_back(
                {ImVec2(pos.x, pos.y + 1.0f * zoom_),
                 std::max(12.0f, 26.0f * zoom_), beast.actorId,
                 static_cast<int>(npcHitCandidates.size())});
        }
    }

    const int hoveredVisitorHit =
        hovered ? pickNpcMarker(npcHitCandidates, ImGui::GetIO().MousePos) : -1;
    if (hoveredVisitorHit >= 0) {
        const auto& candidate =
            npcHitCandidates[static_cast<std::size_t>(hoveredVisitorHit)];
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        draw->AddCircle(candidate.center, candidate.radius + 3.0f,
            IM_COL32(232, 184, 75, 255), 0, 1.8f);
    }

    // Player marker: interpolated from the walk controller exactly like the
    // authored wilds (cellCenterWorld goes through worldToScreen so pan,
    // zoom, and the canvas origin all apply).
    {
        const auto& walkState = walk_.state();
        const float visX = static_cast<float>(walkState.visualFrom.x) +
            static_cast<float>(walkState.visualTo.x - walkState.visualFrom.x) *
                static_cast<float>(walkState.stepProgress);
        const float visY = static_cast<float>(walkState.visualFrom.y) +
            static_cast<float>(walkState.visualTo.y - walkState.visualFrom.y) *
                static_cast<float>(walkState.stepProgress);
        const TownPoint playerWorld = projection_.cellCenterWorld(visX, visY);
        const ImVec2 pos = toIm(projection_.worldToScreen(playerWorld));
        const double now = ImGui::GetTime();
        const float pulse = 2.0f + static_cast<float>(std::sin(now * 2.0)) * 1.5f;
        draw->AddCircle(pos, 9.0f * zoom_ + pulse,
            IM_COL32(232, 184, 75, 220), 24, 1.6f);
        draw->AddTriangleFilled(ImVec2(pos.x, pos.y - 8.0f * zoom_),
            ImVec2(pos.x - 5.0f * zoom_, pos.y + 4.0f * zoom_),
            ImVec2(pos.x + 5.0f * zoom_, pos.y + 4.0f * zoom_),
            IM_COL32(240, 214, 130, 255));
    }

    if (selectedX_ >= 0 && selectedY_ >= 0) {
        TownPoint quad[4];
        projection_.cellQuadScreen(selectedX_, selectedY_, quad);
        draw->AddQuad(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]), toIm(quad[3]),
            IM_COL32(232, 184, 75, 255), 2.0f);
    }

    if (hovered && hoveredVisitorHit >= 0) {
        const std::string& hoveredId =
            npcHitCandidates[static_cast<std::size_t>(hoveredVisitorHit)].npcId;
        if (const auto beast = session.findWildBeast(hoveredId);
            beast.has_value()) {
            ImGui::BeginTooltip();
            ImGui::Text("%s", beast->name.c_str());
            ImGui::TextDisabled("%s | Tier %d", beast->kind.c_str(), beast->tier);
            ImGui::TextDisabled("Click to inspect");
            ImGui::EndTooltip();
        } else if (const auto* npc = session.findNpc(hoveredId); npc != nullptr) {
            ImGui::BeginTooltip();
            ImGui::Text("%s", npc->character.name.c_str());
            ImGui::TextDisabled("%s", npc->occupation.c_str());
            ImGui::TextDisabled("Click to talk");
            ImGui::EndTooltip();
        }
    } else if (hovered) {
        int hoverX = -1;
        int hoverY = -1;
        if (projection_.screenToCell({mouse.x, mouse.y}, hoverX, hoverY) &&
            hoverX >= 0 && hoverY >= 0 && hoverX < area.width &&
            hoverY < area.height) {
            const auto* cell = area.cell(hoverX, hoverY);
            if (cell != nullptr) {
                ImGui::BeginTooltip();
                ImGui::Text("%s", kindLabel(cell->kind));
                ImGui::TextDisabled("Qi %.2f%s%s", cell->qi,
                    cell->element.empty() ? "" : " | ",
                    cell->element.empty() ? "" : cell->element.c_str());
                if (!cell->walkable) ImGui::TextDisabled("Impassable");
                ImGui::EndTooltip();
            }
        }
    }

    if (clicked && hovered && hoveredVisitorHit >= 0) {
        pendingOpenNpcId_ =
            npcHitCandidates[static_cast<std::size_t>(hoveredVisitorHit)].npcId;
    } else if (clicked && hovered) {
        int cellX = -1;
        int cellY = -1;
        if (projection_.screenToCell({mouse.x, mouse.y}, cellX, cellY) &&
            cellX >= 0 && cellY >= 0 && cellX < area.width &&
            cellY < area.height && area.walkable(cellX, cellY)) {
            selectedX_ = cellX;
            selectedY_ = cellY;
            startWalkTo(session, {cellX, cellY});
        }
    }
    if (hovered && !ImGui::GetIO().WantTextInput) {
        int dx = 0;
        int dy = 0;
        if (ImGui::IsKeyPressed(ImGuiKey_W, false) ||
            ImGui::IsKeyPressed(ImGuiKey_UpArrow, false)) dy = -1;
        else if (ImGui::IsKeyPressed(ImGuiKey_S, false) ||
                 ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) dy = 1;
        else if (ImGui::IsKeyPressed(ImGuiKey_A, false) ||
                 ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) dx = -1;
        else if (ImGui::IsKeyPressed(ImGuiKey_D, false) ||
                 ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) dx = 1;
        if ((dx != 0 || dy != 0) && !walk_.active()) {
            const auto player = playerCell();
            if (area.walkable(player.x + dx, player.y + dy))
                startWalkTo(session, {player.x + dx, player.y + dy});
        }
    }

    ImGui::TextDisabled("Click open ground to walk | Click a person to talk | WASD moves | wheel: zoom | middle-drag: pan");
    ImGui::EndChild();
}

void LocalAreaPanel::drawInspector(app::GameSession& session) {
    const auto& area = session.localArea();
    ImGui::BeginChild("##local-inspector", ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);

    if (selectedX_ >= 0 && selectedY_ >= 0) {
        if (const auto* cell = area.cell(selectedX_, selectedY_)) {
            ImGui::TextColored(tokens::Gold500, "%s", kindLabel(cell->kind));
            ImGui::Text("Qi %.2f%s%s", cell->qi,
                cell->element.empty() ? "" : " | ",
                cell->element.empty() ? "" : cell->element.c_str());
            if (!cell->walkable) ImGui::TextDisabled("Impassable");
            if (cell->kind == systems::LocalCellKind::CaveMouth)
                ImGui::TextDisabled("A stair of stone leads down.");
            if (cell->kind == systems::LocalCellKind::PeakTrail)
                ImGui::TextDisabled("The trail climbs above the treeline.");
            ImGui::Separator();
        }
    }

    const systems::LocalProp* nearest = nullptr;
    int nearestDistance = 999;
    for (const auto& prop : area.props) {
        const int distance = std::abs(prop.x - session.state().localPlayerX) +
            std::abs(prop.y - session.state().localPlayerY);
        if (distance < nearestDistance) {
            nearestDistance = distance;
            nearest = &prop;
        }
    }
    ImGui::TextDisabled("Resources");
    if (area.props.empty()) {
        ImGui::TextDisabled("This ground offers nothing to gather.");
    } else {
        for (const auto& prop : area.props) {
            const int distance = std::abs(prop.x - session.state().localPlayerX) +
                std::abs(prop.y - session.state().localPlayerY);
            if (distance > 6) continue;
            ImGui::Text("%s %s%s", prop.kind == "mine" ? "[ore]"
                : prop.kind == "fish" ? "[water]" : prop.kind == "hive" ? "[hive]"
                : "[herb]", prop.itemId.c_str(),
                distance <= 1 ? " (in reach)" : "");
        }
    }
    ImGui::BeginDisabled(nearest == nullptr || nearestDistance > 1 ||
        session.state().activity.active);
    if (ImGui::Button("Gather from reach##local-gather", ImVec2(-1.0f, 0.0f))) {
        core::Command command;
        command.type = core::CommandType::ScavengeLocal;
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();
    if (nearest == nullptr || nearestDistance > 1)
        ImGui::TextDisabled("Walk next to a resource to gather it.");

    ImGui::Separator();
    ImGui::TextDisabled("Visitors");
    const auto visitors = session.localAreaVisitors();
    if (visitors.empty()) {
        ImGui::TextDisabled("No one else is out here.");
    } else {
        for (const auto* npc : visitors) {
            ImGui::PushID(npc->persistentId.c_str());
            if (ImGui::SmallButton(npc->character.name.c_str()))
                pendingOpenNpcId_ = npc->persistentId;
            if (npc->currentLocationId != area.id) {
                ImGui::SameLine();
                ImGui::TextDisabled("(nearby)");
            }
            ImGui::PopID();
        }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Wildlife");
    {
        const auto beasts = session.wildBeastsAt(area.id);
        if (beasts.empty()) {
            ImGui::TextDisabled("No beasts about right now.");
        } else {
            for (const auto& beast : beasts) {
                ImGui::PushID(beast.actorId.c_str());
                if (ImGui::SmallButton(beast.name.c_str()))
                    pendingOpenNpcId_ = beast.actorId;
                ImGui::SameLine();
                ImGui::TextDisabled("- %s Tier %d", beast.kind.c_str(), beast.tier);
                ImGui::PopID();
            }
        }
    }

    ImGui::Separator();
    ImGui::TextDisabled("Environment");
    ImGui::TextWrapped("%s", session.environmentSummary().c_str());
    const auto* worldCell = session.currentWorldCell();
    if (worldCell != nullptr && !worldCell->hazard.empty())
        ImGui::TextColored(tokens::Cinnabar, "Hazard: %s", worldCell->hazard.c_str());
    ImGui::EndChild();
}

} // namespace terra::ui
