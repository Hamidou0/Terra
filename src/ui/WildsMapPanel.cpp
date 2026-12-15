#include "WildsMapPanel.h"

#include "NpcMarkerHit.h"
#include "Theme.h"
#include "components/Widgets.h"
#include "theme/Assets.h"
#include "theme/Tokens.h"
#include "visuals/BiomeLook.h"
#include "visuals/Visuals.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace terra::ui {
namespace {

ImVec2 toIm(TownPoint point) { return ImVec2(point.x, point.y); }

ImU32 cellColor(systems::WildsCellKind kind) {
    switch (kind) {
    case systems::WildsCellKind::Grass: return IM_COL32(72, 96, 62, 255);
    case systems::WildsCellKind::Path: return IM_COL32(112, 96, 68, 255);
    case systems::WildsCellKind::Water: return IM_COL32(58, 100, 142, 255);
    case systems::WildsCellKind::Tree: return IM_COL32(38, 70, 46, 255);
    case systems::WildsCellKind::Rock: return IM_COL32(94, 94, 86, 255);
    case systems::WildsCellKind::Flower: return IM_COL32(92, 120, 68, 255);
    case systems::WildsCellKind::Field: return IM_COL32(124, 122, 70, 255);
    case systems::WildsCellKind::Garden: return IM_COL32(88, 122, 62, 255);
    case systems::WildsCellKind::Resource: return IM_COL32(84, 128, 76, 255);
    case systems::WildsCellKind::Hive: return IM_COL32(156, 128, 58, 255);
    case systems::WildsCellKind::Camp: return IM_COL32(126, 98, 62, 255);
    case systems::WildsCellKind::Waystation: return IM_COL32(112, 102, 88, 255);
    case systems::WildsCellKind::Exit: return IM_COL32(156, 132, 76, 255);
    }
    return IM_COL32(72, 96, 62, 255);
}

const char* kindLabel(systems::WildsCellKind kind) {
    switch (kind) {
    case systems::WildsCellKind::Grass: return "grass";
    case systems::WildsCellKind::Path: return "path";
    case systems::WildsCellKind::Water: return "water";
    case systems::WildsCellKind::Tree: return "trees";
    case systems::WildsCellKind::Rock: return "rock";
    case systems::WildsCellKind::Flower: return "flowers";
    case systems::WildsCellKind::Field: return "field";
    case systems::WildsCellKind::Garden: return "garden";
    case systems::WildsCellKind::Resource: return "resource";
    case systems::WildsCellKind::Hive: return "hive";
    case systems::WildsCellKind::Camp: return "camp";
    case systems::WildsCellKind::Waystation: return "waystation";
    case systems::WildsCellKind::Exit: return "entrance";
    }
    return "ground";
}

// Terrain-kind texture id for an authored wilds cell. Grass keeps the town
// grass variants; every other kind has its own terrain_<id> tile set.
const char* wildTerrainId(systems::WildsCellKind kind) {
    switch (kind) {
    case systems::WildsCellKind::Grass: return "";
    case systems::WildsCellKind::Path: return "path";
    case systems::WildsCellKind::Water: return "water";
    case systems::WildsCellKind::Tree: return "forest";
    case systems::WildsCellKind::Rock: return "rock";
    case systems::WildsCellKind::Flower: return "flower";
    case systems::WildsCellKind::Field: return "field";
    case systems::WildsCellKind::Garden: return "garden";
    case systems::WildsCellKind::Resource: return "resource";
    case systems::WildsCellKind::Hive: return "hive";
    case systems::WildsCellKind::Camp: return "camp";
    case systems::WildsCellKind::Waystation: return "waystation";
    case systems::WildsCellKind::Exit: return "exit";
    }
    return "";
}

bool drawWildGroundQuad(ImDrawList* draw, ImTextureID texture,
                        const TownPoint quad[4], const std::string& textureName,
                        ImU32 tint, bool diamond = false) {
    if (texture == 0) return false;
    const bool mirrorU = visuals::hash01(textureName, 7u) > 0.5f;
    const bool mirrorV = visuals::hash01(textureName, 9u) > 0.5f;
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

bool drawWildSpriteFooted(ImDrawList* draw, ImTextureID texture, ImVec2 feet,
                          float widthPx, float heightPx) {
    if (texture == 0) return false;
    draw->AddImage(texture,
        ImVec2(feet.x - widthPx * 0.5f, feet.y - heightPx),
        ImVec2(feet.x + widthPx * 0.5f, feet.y),
        ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
        IM_COL32(255, 255, 255, 255));
    return true;
}

const systems::WildsProp* propAt(const systems::WildsMap& map, int x, int y) {
    for (const auto& prop : map.props)
        if (prop.x == x && prop.y == y) return &prop;
    return nullptr;
}

} // namespace

void WildsMapPanel::resetFor(app::GameSession& session,
                             const registry::LocationDefinition& location,
                             const registry::TownDefinition& town) {
    (void)town;
    locationId_ = location.id;
    map_ = systems::WildsMapEngine::generate(location, session.data());
    {
        // Resume at the persisted committed cell for this location when we
        // have one; otherwise the entrance (first visit / stale save).
        systems::GridPoint startCell = map_.entrance;
        const auto& saved = session.state();
        if (saved.wildsPlayerLocationId == location.id &&
            saved.wildsPlayerX >= 0 && saved.wildsPlayerY >= 0 &&
            map_.walkable(saved.wildsPlayerX, saved.wildsPlayerY))
            startCell = {saved.wildsPlayerX, saved.wildsPlayerY};
        walk_.start({startCell});
        lastCommittedWalk_ = startCell;
    }
    projection_ = TownProjection{};
    projection_.mode = TownViewMode::Isometric;
    projection_.tileWidth = 48.0f;
    projection_.tileHeight = 24.0f;
    zoom_ = 1.0f;
    pan_ = {0.0f, 0.0f};
    fitPending_ = true;
}

systems::GridPoint WildsMapPanel::playerCell() const {
    return walk_.state().committed;
}

void WildsMapPanel::startWalkTo(const systems::GridPoint& target) {
    std::vector<systems::GridPoint> path;
    if (!systems::WildsMapEngine::path(map_, playerCell(), target, path)) return;
    if (path.size() < 2) return;
    walk_.start(std::move(path));
}

void WildsMapPanel::ensureTextureCache() {
    if (textureCacheLocationId_ == map_.locationId &&
        textureCacheAssets_ == assets_ &&
        cellTextures_.size() == map_.cells.size())
        return;
    cellTextures_.assign(map_.cells.size(), CellTextureCache{});
    for (int y = 0; y < map_.height; ++y) {
        for (int x = 0; x < map_.width; ++x) {
            const auto* cell = map_.cell(x, y);
            if (cell == nullptr) continue;
            const std::size_t index =
                static_cast<std::size_t>(y * map_.width + x);
            if (index >= cellTextures_.size()) continue;
            const unsigned salt = static_cast<unsigned>(x * 53 + y * 29);
            CellTextureCache& entry = cellTextures_[index];

            ImTextureID texture = 0;
            if (const char* terrainId = wildTerrainId(cell->kind);
                terrainId[0] != '\0') {
                entry.name = visuals::terrainTextureName(terrainId, "", salt);
                texture = assets_ != nullptr ? assets_->texture(entry.name.c_str()) : 0;
                entry.tint = IM_COL32(255, 255, 255, 255);
            }
            if (texture == 0) {
                const char* textureBase = "ground_grass";
                int variants = 4;
                switch (cell->kind) {
                case systems::WildsCellKind::Water:
                    textureBase = "ground_water"; variants = 1; break;
                case systems::WildsCellKind::Rock:
                    textureBase = "ground_stone"; variants = 3; break;
                case systems::WildsCellKind::Path:
                case systems::WildsCellKind::Camp:
                case systems::WildsCellKind::Waystation:
                case systems::WildsCellKind::Exit:
                    textureBase = "ground_dirt"; variants = 1; break;
                default:
                    textureBase = "ground_grass"; variants = 4; break;
                }
                entry.name = visuals::groundTextureName(textureBase, salt, variants);
                texture = assets_ != nullptr ? assets_->texture(entry.name.c_str()) : 0;
                entry.tint = cellColor(cell->kind);
            }
            entry.texture = texture;
            entry.diamond = assets_ != nullptr && assets_->diamond(entry.name.c_str());

            if (cell->kind == systems::WildsCellKind::Tree ||
                cell->kind == systems::WildsCellKind::Rock) {
                std::string spriteId;
                entry.spriteSize = 48.0f;
                if (cell->kind == systems::WildsCellKind::Tree) {
                    const float pick = visuals::hash01(map_.locationKind, salt);
                    spriteId = pick < 0.4f ? "tree_pine"
                        : pick < 0.8f ? "tree_broadleaf" : "tree_dead";
                    entry.spriteSize = 60.0f;
                } else {
                    spriteId = "rock_cluster";
                }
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
    textureCacheLocationId_ = map_.locationId;
    textureCacheAssets_ = assets_;
}

void WildsMapPanel::draw(app::GameSession& session, float width, float height,
                         const Assets* assets, std::string& openNpcId) {
    assets_ = assets;
    openNpcId.clear();
    pendingOpenNpcId_.clear();
    const auto& state = session.state();
    const auto* location = session.playerLocation();
    const auto* town = session.towns().town(state.currentTownId);
    if (location == nullptr || town == nullptr) {
        ImGui::TextDisabled("You are not in the wilds.");
        return;
    }
    if (locationId_ != location->id || map_.locationId != location->id)
        resetFor(session, *location, *town);

    // Floor the glide speed so high walk multipliers never make the marker
    // effectively teleport between cells.
    const double secondsPerCell = std::max(0.12, 0.65 /
        std::max(0.1, session.townWalkSpeedMultiplier()));
    walk_.advance(ImGui::GetIO().DeltaTime, secondsPerCell);
    {
        const auto committed = walk_.state().committed;
        if (committed.x != lastCommittedWalk_.x ||
            committed.y != lastCommittedWalk_.y) {
            lastCommittedWalk_ = committed;
            session.setWildsPlayerCell(committed.x, committed.y);
        }
    }

    ImGui::TextColored(tokens::Gold500, "%s", location->name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %s | ambient Qi %.2f", location->kind.c_str(),
        location->ambientQi);
    ImGui::Separator();

    const float inspectorWidth = std::min(360.0f * uiScale(), width * 0.38f);
    if (ImGui::BeginTable("##wilds-layout", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Map", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Inspector", ImGuiTableColumnFlags_WidthFixed,
            inspectorWidth);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        drawMap(session, *location, width - inspectorWidth - 12.0f, height);
        ImGui::TableNextColumn();
        drawInspector(session, *location);
        ImGui::EndTable();
    }
    if (!pendingOpenNpcId_.empty()) openNpcId = pendingOpenNpcId_;
}

void WildsMapPanel::drawMap(app::GameSession& session,
                            const registry::LocationDefinition& location,
                            float width, float height) {
    (void)location;
    ImGui::BeginChild("##wilds-map", ImVec2(width, std::max(240.0f, height - 6.0f)),
        ImGuiChildFlags_Borders);
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const ImVec2 canvasSize(std::max(1.0f, available.x), std::max(1.0f, available.y));
    ImGui::InvisibleButton("##wilds-canvas", canvasSize,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    const float mapWorldWidth = static_cast<float>(map_.width + map_.height) *
        projection_.tileWidth * 0.5f;
    const float mapWorldHeight = static_cast<float>(map_.width + map_.height) *
        projection_.tileHeight * 0.5f;
    if (fitPending_) {
        zoom_ = std::clamp(std::min(
            (canvasSize.x - 40.0f) / std::max(1.0f, mapWorldWidth),
            (canvasSize.y - 40.0f) / std::max(1.0f, mapWorldHeight)),
            0.35f, 1.6f);
        pan_ = {canvasSize.x * 0.5f, 24.0f * zoom_};
        fitPending_ = false;
    }
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
        zoom_ = std::clamp(zoom_ + ImGui::GetIO().MouseWheel * 0.08f, 0.35f, 2.2f);
    }
    if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        pan_.x += ImGui::GetIO().MouseDelta.x;
        pan_.y += ImGui::GetIO().MouseDelta.y;
    }
    projection_.origin = {canvasPos.x, canvasPos.y};
    projection_.pan = pan_;
    projection_.zoom = zoom_;

    draw->AddRectFilled(canvasPos,
        ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
        IM_COL32(18, 22, 20, 255), 6.0f);

    ensureTextureCache();
    // Pass 1: ground only, grouped by texture. Terrain textures are opaque
    // final-color tiles (tint white); fallback town grounds multiply by the
    // cell color already stored in the cache tint.
    if (map_.width > 0) {
        for (int cellIndex : groundOrder_) {
            const int cellX = cellIndex % map_.width;
            const int cellY = cellIndex / map_.width;
            const auto* cell = map_.cell(cellX, cellY);
            if (cell == nullptr) continue;
            TownPoint quad[4];
            projection_.cellQuadScreen(cellX, cellY, quad);
            {
                const float margin = 70.0f * zoom_;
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
                drawWildGroundQuad(draw, cached.texture, quad, cached.name,
                    cached.tint, cached.diamond);
            } else {
                draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), cellColor(cell->kind));
            }
        }
    }

    // Pass 2: outlines and sprites in row order.
    for (int y = 0; y < map_.height; ++y) {
        for (int x = 0; x < map_.width; ++x) {
            const auto* cell = map_.cell(x, y);
            if (cell == nullptr) continue;
            TownPoint quad[4];
            projection_.cellQuadScreen(x, y, quad);
            {
                const float margin = 70.0f * zoom_;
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
            const std::size_t cellIndex =
                static_cast<std::size_t>(y * map_.width + x);
            const CellTextureCache* cachedGround =
                cellIndex < cellTextures_.size() ? &cellTextures_[cellIndex] : nullptr;
            draw->AddQuad(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]), toIm(quad[3]),
                IM_COL32(20, 26, 22, 90), 1.0f);
            if (assets_ != nullptr && cachedGround != nullptr &&
                cachedGround->spriteSize > 0.0f) {
                const ImVec2 feet = toIm(projection_.cellCenterScreen(x, y));
                drawWildSpriteFooted(draw, cachedGround->sprite,
                    ImVec2(feet.x, feet.y + 6.0f * zoom_),
                    cachedGround->spriteSize * zoom_,
                    cachedGround->spriteSize * zoom_);
            }
        }
    }

    for (const auto& prop : map_.props) {
        const TownPoint center = projection_.cellCenterScreen(prop.x, prop.y);
        const ImU32 color = prop.hive ? IM_COL32(224, 184, 82, 255)
            : prop.kind == systems::WildsCellKind::Waystation
                ? IM_COL32(190, 180, 160, 255)
                : IM_COL32(128, 196, 124, 255);
        draw->AddCircleFilled(toIm(center), 5.0f * zoom_, color);
        draw->AddCircle(toIm(center), 7.0f * zoom_, IM_COL32(20, 24, 20, 220), 0, 1.0f);
    }

    for (int y = 0; y < map_.height; ++y) {
        for (int x = 0; x < map_.width; ++x) {
            const auto* cell = map_.cell(x, y);
            if (cell == nullptr) continue;
            if (cell->kind == systems::WildsCellKind::Exit)
                draw->AddCircleFilled(toIm(projection_.cellCenterScreen(x, y)),
                    6.0f * zoom_, IM_COL32(232, 184, 75, 255));
        }
    }

    // Real simulated visitors stand where the NPC schedule put them.
    std::vector<NpcHitCandidate> npcHitCandidates;
    {
        std::vector<systems::GridPoint> freeCells;
        for (int y = 1; y < map_.height - 1; ++y)
            for (int x = 1; x < map_.width - 1; ++x)
                if (map_.walkable(x, y)) freeCells.push_back({x, y});
        if (!freeCells.empty()) {
            int ordinal = 0;
            for (const auto* npc : session.locationVisitors(map_.locationId)) {
                std::size_t hash = 1469598103934665603ull;
                for (const unsigned char c : npc->persistentId) {
                    hash ^= c;
                    hash *= 1099511628211ull;
                }
                hash += static_cast<std::size_t>(ordinal++) * 11u;
                const auto cell = freeCells[hash % freeCells.size()];
                const TownPoint pos =
                    projection_.cellCenterScreen(cell.x, cell.y);
                draw->AddCircleFilled(ImVec2(pos.x, pos.y - 4.0f * zoom_),
                    4.0f * zoom_, IM_COL32(214, 190, 130, 245), 12);
                draw->AddRectFilled(ImVec2(pos.x - 3.0f * zoom_, pos.y - 1.0f * zoom_),
                    ImVec2(pos.x + 3.0f * zoom_, pos.y + 6.0f * zoom_),
                    IM_COL32(150, 130, 96, 235));
                if (zoom_ >= 1.0f)
                    draw->AddText(ImVec2(pos.x + 7.0f * zoom_,
                            pos.y - 14.0f * zoom_),
                        IM_COL32(232, 224, 200, 235), npc->character.name.c_str());
                npcHitCandidates.push_back(
                    {ImVec2(pos.x, pos.y + 1.0f * zoom_),
                     std::max(12.0f, 14.0f * zoom_), npc->persistentId,
                     static_cast<int>(npcHitCandidates.size())});
            }
            // Real wild beasts (deterministic actors, attackable).
            if (assets_ != nullptr) {
                for (const auto& beast : session.wildBeastsAt(map_.locationId)) {
                    const TownPoint pos =
                        projection_.cellCenterScreen(beast.cell.x, beast.cell.y);
                    if (drawWildSpriteFooted(draw,
                            assets_->texture(beast.sprite.c_str()),
                            ImVec2(pos.x, pos.y + 6.0f * zoom_),
                            52.0f * zoom_, 52.0f * zoom_) &&
                        zoom_ >= 1.0f)
                        draw->AddText(ImVec2(pos.x + 7.0f * zoom_,
                                pos.y - 14.0f * zoom_),
                            IM_COL32(232, 224, 200, 235), beast.name.c_str());
                    npcHitCandidates.push_back(
                        {ImVec2(pos.x, pos.y + 1.0f * zoom_),
                         std::max(12.0f, 26.0f * zoom_), beast.actorId,
                         static_cast<int>(npcHitCandidates.size())});
                }
            }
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

    const auto& walk = walk_.state();
    const float visX = static_cast<float>(walk.visualFrom.x) +
        (static_cast<float>(walk.visualTo.x - walk.visualFrom.x)) *
            static_cast<float>(walk.stepProgress);
    const float visY = static_cast<float>(walk.visualFrom.y) +
        (static_cast<float>(walk.visualTo.y - walk.visualFrom.y)) *
            static_cast<float>(walk.stepProgress);
    const TownPoint playerWorld = projection_.cellCenterWorld(visX, visY);
    const TownPoint playerScreen = projection_.worldToScreen(playerWorld);
    draw->AddCircleFilled(toIm(playerScreen), 7.0f * zoom_,
        IM_COL32(232, 184, 75, 255));
    draw->AddCircle(toIm(playerScreen), 9.0f * zoom_,
        IM_COL32(255, 230, 160, 255), 0, 1.5f);

    int hoverX = -1;
    int hoverY = -1;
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
        TownPoint cellPoint;
        if (projection_.screenToCell({ImGui::GetIO().MousePos.x,
                ImGui::GetIO().MousePos.y}, hoverX, hoverY)) {
            if (hoverX >= 0 && hoverY >= 0 && hoverX < map_.width &&
                hoverY < map_.height) {
                const auto* cell = map_.cell(hoverX, hoverY);
                const auto* prop = propAt(map_, hoverX, hoverY);
                ImGui::BeginTooltip();
                if (prop != nullptr) {
                    const auto item = session.items().items().find(prop->itemId);
                    ImGui::Text("%s", item == session.items().items().end()
                        ? prop->itemId.c_str() : item->second.name.c_str());
                    ImGui::TextDisabled("%s", prop->hive ? "beehive" : "resource");
                } else {
                    ImGui::Text("%s (%d,%d)", cell != nullptr
                        ? kindLabel(cell->kind) : "ground", hoverX, hoverY);
                    if (cell != nullptr && !cell->walkable)
                        ImGui::TextDisabled("Blocked");
                }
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
        if (projection_.screenToCell({ImGui::GetIO().MousePos.x,
                ImGui::GetIO().MousePos.y}, cellX, cellY) &&
            map_.walkable(cellX, cellY)) {
            startWalkTo({cellX, cellY});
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
            if (map_.walkable(player.x + dx, player.y + dy))
                startWalkTo({player.x + dx, player.y + dy});
        }
    }

    ImGui::EndChild();
}

void WildsMapPanel::drawInspector(app::GameSession& session,
                                  const registry::LocationDefinition& location) {
    ImGui::BeginChild("##wilds-inspector", ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    ImGui::TextColored(tokens::Gold500, "%s", location.name.c_str());
    ImGui::TextDisabled("%s | ambient Qi %.2f", location.kind.c_str(),
        location.ambientQi);
    if (const auto pulseIt = session.state().townPulse.find(
            session.state().currentTownId);
        pulseIt != session.state().townPulse.end()) {
        const auto& pulse = pulseIt->second;
        if (pulse.activeEventKind == "bandits")
            ImGui::TextColored(tokens::Warning,
                "Danger: bandit activity on the roads. Guard work pays more.");
        else if (pulse.activeEventKind == "beast")
            ImGui::TextColored(tokens::Warning,
                "Danger: beast sightings nearby. Hunt signs are unreliable.");
    }
    if (!location.elementalLean.empty()) {
        std::string lean;
        for (const auto& [elementId, weight] : location.elementalLean) {
            const auto* element = session.data().element(elementId);
            if (!lean.empty()) lean += ", ";
            lean += (element ? element->name : elementId) + " " +
                std::to_string(weight);
        }
        ImGui::TextDisabled("Leans: %s", lean.c_str());
    }
    ImGui::TextDisabled("Click the ground to walk. Click a person to talk. WASD moves. Wheel zooms.");
    ImGui::Separator();

    ImGui::TextColored(tokens::Success, "Visitors");
    const auto visitors = session.locationVisitors(location.id);
    if (visitors.empty()) {
        ImGui::TextDisabled("No one else is out here right now.");
    } else {
        for (const auto* npc : visitors) {
            ImGui::PushID(npc->persistentId.c_str());
            if (ImGui::SmallButton(npc->character.name.c_str()))
                pendingOpenNpcId_ = npc->persistentId;
            ImGui::SameLine();
            ImGui::TextDisabled("- %s", npc->occupation.c_str());
            ImGui::PopID();
        }
    }
    ImGui::Separator();
    ImGui::TextColored(tokens::Success, "Wildlife");
    {
        const auto beasts = session.wildBeastsAt(location.id);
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

    const auto player = playerCell();
    const auto near = [&player](int x, int y) {
        return std::abs(player.x - x) + std::abs(player.y - y) <= 1;
    };

    ImGui::TextColored(tokens::Success, "Nearby");
    bool anyProp = false;
    for (const auto& prop : map_.props) {
        anyProp = true;
        const auto item = session.items().items().find(prop.itemId);
        const std::string name = item == session.items().items().end()
            ? prop.itemId : item->second.name;
        ImGui::PushID(prop.x * 4096 + prop.y);
        ImGui::Text("%s (%d,%d)", name.c_str(), prop.x, prop.y);
        ImGui::SameLine();
        const bool close = near(prop.x, prop.y);
        ImGui::BeginDisabled(!close || session.state().activity.active);
        if (prop.hive) {
            if (ImGui::SmallButton("Tend bees")) {
                core::Command command;
                command.type = core::CommandType::TendHive;
                command.targetId = location.id;
                session.setStatus(session.execute(command).message);
            }
        } else {
            if (ImGui::SmallButton("Gather 2h")) {
                core::Command command;
                command.type = core::CommandType::BeginActivity;
                command.activityKind = core::ActivityKind::Gather;
                command.targetId = location.id + "|" + prop.itemId;
                command.locationId = location.id;
                command.amount = 2.0;
                session.setStatus(session.execute(command).message);
            }
        }
        ImGui::EndDisabled();
        if (!close) {
            ImGui::SameLine();
            ImGui::TextDisabled("walk closer");
        }
        ImGui::PopID();
    }
    if (!anyProp) ImGui::TextDisabled("Nothing to gather here.");
    ImGui::Separator();

    ImGui::TextColored(tokens::Success, "Hunt");
    bool anyHunt = false;
    for (const auto& animal : session.data().animals()) {
        if (std::find(animal.habitats.begin(), animal.habitats.end(),
                location.kind) == animal.habitats.end())
            continue;
        if (location.ambientQi + 1.0e-9 < animal.minAmbient) continue;
        anyHunt = true;
        ImGui::PushID(("hunt-" + animal.id).c_str());
        ImGui::Text("%s", animal.name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s | %d%% signs", animal.kind.c_str(),
            static_cast<int>(std::lround(animal.huntChance * 100.0)));
        ImGui::SameLine();
        ImGui::BeginDisabled(session.state().activity.active);
        if (ImGui::SmallButton("Hunt 2h")) {
            core::Command command;
            command.type = core::CommandType::LookForTarget;
            command.targetId = animal.id;
            command.locationId = location.id;
            session.setStatus(session.execute(command).message);
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    if (!anyHunt) ImGui::TextDisabled("No huntable sign in this terrain.");
    ImGui::Separator();

    ImGui::TextColored(tokens::Success, "Work here");
    bool anyWork = false;
    for (const auto& activityId : location.activities) {
        const auto& activities = session.data().activities();
        const auto found = std::find_if(activities.begin(), activities.end(),
            [&activityId](const registry::ActivityDefinition& entry) {
                return entry.id == activityId;
            });
        if (found == activities.end() || !found->isJob()) continue;
        anyWork = true;
        ImGui::PushID(activityId.c_str());
        ImGui::Text("%s", found->name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("| %s | %.0f g/h", found->jobClass.c_str(),
            found->goldRewardPerHour);
        const bool workedToday = session.dailyJobWorkedToday(activityId, "");
        ImGui::SameLine();
        ImGui::BeginDisabled(session.state().activity.active || workedToday);
        if (ImGui::SmallButton(workedToday ? "Worked today" : "Work")) {
            core::Command command;
            command.type = core::CommandType::BeginActivity;
            command.activityKind = core::ActivityKind::Activity;
            command.targetId = activityId;
            command.locationId = location.id;
            command.amount = found->baseHours;
            session.setStatus(session.execute(command).message);
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    if (!anyWork) ImGui::TextDisabled("No paid work is posted here.");
    ImGui::Separator();

    ImGui::TextColored(tokens::Success, "Sites");
    bool anySite = false;
    for (const auto& site : session.state().discoveredSites) {
        if (site.parentId != location.id) continue;
        anySite = true;
        const auto* tmpl = session.data().hiddenSite(site.templateId);
        ImGui::PushID(site.instanceId.c_str());
        ImGui::Text("%s", tmpl ? tmpl->name.c_str() : site.templateId.c_str());
        if (ImGui::SmallButton("Enter")) {
            core::Command command;
            command.type = core::CommandType::EnterHiddenSite;
            command.targetId = site.instanceId;
            session.setStatus(session.execute(command).message);
        }
        ImGui::PopID();
    }
    if (!anySite) ImGui::TextDisabled("No discovered sites here.");
    ImGui::Separator();

    ImGui::TextColored(tokens::Success, "Camp and travel");
    if (ImGui::Button("Camp here (sleep outside)")) {
        core::Command command;
        command.type = core::CommandType::BeginActivity;
        command.activityKind = core::ActivityKind::Sleep;
        command.locationId = session.state().currentTownId;
        command.amount = 8.0;
        session.setStatus(session.execute(command).message);
    }
    if (ImGui::Button("Return to town")) {
        core::Command command;
        command.type = core::CommandType::LeaveLocation;
        session.setStatus(session.execute(command).message);
    }
    ImGui::TextDisabled("All road, waystation, cooking, trap, and look-for actions stay in the Routes drawer.");
    ImGui::EndChild();
}

} // namespace terra::ui
