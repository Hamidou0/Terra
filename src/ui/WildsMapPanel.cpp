#include "WildsMapPanel.h"

#include "GroundTileUv.h"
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
    case systems::WildsCellKind::Mushroom: return IM_COL32(96, 72, 108, 255);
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
    case systems::WildsCellKind::Mushroom: return "mushrooms";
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
    case systems::WildsCellKind::Mushroom: return "mushroom";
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
                        const TownPoint quad[4], ImU32 tint, bool diamond,
                        bool mirrorU, bool mirrorV) {
    if (texture == 0) return false;
    const ImVec2 uvTop = diamond ? diamondGroundUv(0, mirrorU, mirrorV)
                                 : ImVec2(mirrorU ? 1.0f : 0.0f, mirrorV ? 1.0f : 0.0f);
    const ImVec2 uvRight = diamond ? diamondGroundUv(1, mirrorU, mirrorV)
                                   : ImVec2(mirrorU ? 0.0f : 1.0f, mirrorV ? 1.0f : 0.0f);
    const ImVec2 uvBottom = diamond ? diamondGroundUv(2, mirrorU, mirrorV)
                                    : ImVec2(mirrorU ? 1.0f : 0.0f, mirrorV ? 0.0f : 1.0f);
    const ImVec2 uvLeft = diamond ? diamondGroundUv(3, mirrorU, mirrorV)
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
        session.setWildsPlayerCell(startCell.x, startCell.y);
        startedAttackApproachSerial_ = 0;
        session.cancelPendingAttackApproach();
    }
    projection_ = TownProjection{};
    projection_.mode = TownViewMode::Isometric;
    projection_.tileWidth = 48.0f;
    projection_.tileHeight = 24.0f;
    zoom_ = 1.0f;
    pan_ = {0.0f, 0.0f};
    fitPending_ = true;
    followPlayer_ = true;
}

systems::GridPoint WildsMapPanel::playerCell() const {
    return walk_.state().committed;
}

void WildsMapPanel::startWalkTo(app::GameSession& session,
                                const systems::GridPoint& target) {
    session.cancelPendingAttackApproach();
    std::vector<systems::GridPoint> path;
    if (!systems::WildsMapEngine::path(map_, playerCell(), target, path)) return;
    if (path.size() < 2) return;
    walk_.start(std::move(path));
    followPlayer_ = true;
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
            entry.mirrorU = visuals::hash01(entry.name, 7u) > 0.5f;
            entry.mirrorV = visuals::hash01(entry.name, 9u) > 0.5f;

            if (cell->kind == systems::WildsCellKind::Tree ||
                cell->kind == systems::WildsCellKind::Rock ||
                cell->kind == systems::WildsCellKind::Mushroom) {
                std::string spriteId;
                entry.spriteSize = 48.0f;
                if (cell->kind == systems::WildsCellKind::Tree) {
                    const float pick = visuals::hash01(map_.locationKind, salt);
                    spriteId = pick < 0.4f ? "tree_pine"
                        : pick < 0.8f ? "tree_broadleaf" : "tree_dead";
                    entry.spriteSize = 60.0f;
                } else if (cell->kind == systems::WildsCellKind::Mushroom) {
                    spriteId = "mushroom_cluster";
                    entry.spriteSize = 44.0f;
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
    // Visitor stand cells depend only on the generated map, so build them once.
    freeCells_.clear();
    for (int y = 1; y < map_.height - 1; ++y)
        for (int x = 1; x < map_.width - 1; ++x)
            if (map_.walkable(x, y)) freeCells_.push_back({x, y});
    textureCacheLocationId_ = map_.locationId;
    textureCacheAssets_ = assets_;
}

void WildsMapPanel::refreshPopulationCache(app::GameSession& session,
                                           const std::string& locationId) {
    visitors_ = session.locationVisitors(locationId);
    const auto& state = session.state();
    std::size_t killCount = 0;
    long long killStamp = 0;
    if (const auto it = state.wildBeastKills.find(locationId);
        it != state.wildBeastKills.end()) {
        killCount = it->second.size();
        for (const auto& [actorId, day] : it->second) {
            (void)actorId;
            killStamp += day;
        }
    }
    if (beastsLocationId_ == locationId && beastsDay_ == state.world.day &&
        beastsKillCount_ == killCount && beastsKillStamp_ == killStamp)
        return;
    beastsLocationId_ = locationId;
    beastsDay_ = state.world.day;
    beastsKillCount_ = killCount;
    beastsKillStamp_ = killStamp;
    beasts_ = session.wildBeastsAt(locationId);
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
    ensureTextureCache();
    refreshPopulationCache(session, location->id);

    {
        std::vector<systems::GridPoint> approachPath;
        std::uint64_t approachSerial = 0;
        if (session.pendingWildernessAttackPath(approachPath, approachSerial) &&
            approachSerial != startedAttackApproachSerial_) {
            startedAttackApproachSerial_ = approachSerial;
            walk_.start(std::move(approachPath));
            followPlayer_ = true;
            lastCommittedWalk_ = walk_.state().committed;
        }
    }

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
    if (walk_.consumeArrival() && session.hasPendingAttackApproach()) {
        const std::string approachMessage =
            session.completePendingWildernessAttackApproach();
        if (!approachMessage.empty()) session.setStatus(approachMessage);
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
    const float frameDt = std::clamp(static_cast<float>(ImGui::GetIO().DeltaTime),
        0.0f, 0.5f);
    session.advanceWildernessMotion(frameDt);
    {
        ensureTextureCache();
        std::vector<systems::WildernessMoverSeed> seeds;
        seeds.reserve(visitors_.size());
        if (!freeCells_.empty()) {
            int ordinal = 0;
            for (const auto* npc : visitors_) {
                std::size_t hash = 1469598103934665603ull;
                for (const unsigned char c : npc->persistentId) {
                    hash ^= c;
                    hash *= 1099511628211ull;
                }
                hash += static_cast<std::size_t>(ordinal++) * 11u;
                seeds.push_back({npc->persistentId,
                                 freeCells_[hash % freeCells_.size()], 1.95});
            }
        }
        visitorMotion_.sync(session.currentWildernessArea(), seeds);
        visitorMotion_.advance(frameDt);
    }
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
    const auto visiblePropAt = [this, &session](int x, int y) -> const systems::WildsProp* {
        const auto* prop = propAt(map_, x, y);
        if (prop == nullptr) return nullptr;
        if (prop->hidden && !session.isResourceRevealed(prop->nodeId)) return nullptr;
        return prop;
    };

    const auto playerGridVisual = [this]() {
        const auto& walkState = walk_.state();
        return TownPoint{
            static_cast<float>(walkState.visualFrom.x) +
                static_cast<float>(walkState.visualTo.x - walkState.visualFrom.x) *
                    static_cast<float>(walkState.stepProgress),
            static_cast<float>(walkState.visualFrom.y) +
                static_cast<float>(walkState.visualTo.y - walkState.visualFrom.y) *
                    static_cast<float>(walkState.stepProgress)};
    };
    const auto centerOnPlayer = [&](bool snap) {
        const TownPoint visual = playerGridVisual();
        const TownPoint world = projection_.cellCenterWorld(visual.x, visual.y);
        const float targetX = canvasSize.x * 0.5f - world.x * zoom_;
        const float targetY = canvasSize.y * 0.5f - world.y * zoom_;
        if (snap) {
            pan_.x = targetX;
            pan_.y = targetY;
        } else {
            pan_.x += (targetX - pan_.x) * 0.24f;
            pan_.y += (targetY - pan_.y) * 0.24f;
        }
    };
    if (fitPending_) {
        // Center on the avatar at a playable zoom; the wheel still allows
        // pulling out to inspect the full 64x48 area.
        zoom_ = std::clamp(std::min(canvasSize.x / 1150.0f,
                                    canvasSize.y / 720.0f), 0.55f, 1.0f);
        followPlayer_ = true;
        projection_.origin = {canvasPos.x, canvasPos.y};
        projection_.zoom = zoom_;
        projection_.pan = pan_;
        centerOnPlayer(true);
        fitPending_ = false;
    }
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
        projection_.origin = {canvasPos.x, canvasPos.y};
        projection_.pan = pan_;
        projection_.zoom = zoom_;
        const TownPoint before = projection_.screenToWorld(
            {ImGui::GetIO().MousePos.x, ImGui::GetIO().MousePos.y});
        zoom_ = std::clamp(zoom_ * std::pow(1.15f, ImGui::GetIO().MouseWheel),
            0.35f, 2.2f);
        pan_.x = (ImGui::GetIO().MousePos.x - canvasPos.x) - before.x * zoom_;
        pan_.y = (ImGui::GetIO().MousePos.y - canvasPos.y) - before.y * zoom_;
        followPlayer_ = false;
    }
    if (hovered && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle) ||
            ImGui::IsMouseDragging(ImGuiMouseButton_Right))) {
        pan_.x += ImGui::GetIO().MouseDelta.x;
        pan_.y += ImGui::GetIO().MouseDelta.y;
        followPlayer_ = false;
    }
    projection_.origin = {canvasPos.x, canvasPos.y};
    projection_.zoom = zoom_;
    projection_.pan = pan_;
    if (followPlayer_) centerOnPlayer(false);
    projection_.pan = pan_;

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
                drawWildGroundQuad(draw, cached.texture, quad, cached.tint,
                    cached.diamond, cached.mirrorU, cached.mirrorV);
            } else {
                draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), cellColor(cell->kind));
            }
        }
    }

    // Pass 2: collect visible cells once in row order. Outlines then form a
    // single solid batch, followed by the sprite images, instead of switching
    // between solid and sprite textures on every tree/rock cell.
    auto& visibleCells = visibleCellsScratch_;
    visibleCells.clear();
    if (visibleCells.capacity() < map_.cells.size())
        visibleCells.reserve(map_.cells.size());
    {
        const float margin = 70.0f * zoom_;
        const float canvasRight = canvasPos.x + canvasSize.x + margin;
        const float canvasBottom = canvasPos.y + canvasSize.y + margin;
        for (int y = 0; y < map_.height; ++y) {
            for (int x = 0; x < map_.width; ++x) {
                if (map_.cell(x, y) == nullptr) continue;
                TownPoint quad[4];
                projection_.cellQuadScreen(x, y, quad);
                float minX = quad[0].x, maxX = quad[0].x;
                float minY = quad[0].y, maxY = quad[0].y;
                for (int i = 1; i < 4; ++i) {
                    minX = std::min(minX, quad[i].x);
                    maxX = std::max(maxX, quad[i].x);
                    minY = std::min(minY, quad[i].y);
                    maxY = std::max(maxY, quad[i].y);
                }
                if (maxX < canvasPos.x - margin || minX > canvasRight ||
                    maxY < canvasPos.y - margin || minY > canvasBottom)
                    continue;
                visibleCells.push_back(y * map_.width + x);
            }
        }
    }
    for (int cellIndex : visibleCells) {
        const std::size_t index = static_cast<std::size_t>(cellIndex);
        if (index >= cellTextures_.size()) continue;
        const CellTextureCache& cachedGround = cellTextures_[index];
        if (assets_ == nullptr || cachedGround.spriteSize <= 0.0f) continue;
        const int x = cellIndex % map_.width;
        const int y = cellIndex / map_.width;
        const ImVec2 feet = toIm(projection_.cellCenterScreen(x, y));
        drawWildSpriteFooted(draw, cachedGround.sprite,
            ImVec2(feet.x, feet.y + 6.0f * zoom_),
            cachedGround.spriteSize * zoom_,
            cachedGround.spriteSize * zoom_);
    }

    for (const auto& prop : map_.props) {
        if (prop.hidden && !session.isResourceRevealed(prop.nodeId)) continue;
        const TownPoint center = projection_.cellCenterScreen(prop.x, prop.y);
        if (prop.itemId == "mushroom") {
            const auto* cell = map_.cell(prop.x, prop.y);
            // Terrain mushroom cells already draw their own object sprite.
            if (cell != nullptr && cell->kind == systems::WildsCellKind::Mushroom)
                continue;
            const std::string spriteName = visuals::spriteTextureName(
                "mushroom_cluster", static_cast<unsigned>(prop.x * 97 + prop.y * 31));
            const ImTextureID tex = assets_ != nullptr
                ? assets_->texture(spriteName.c_str()) : 0;
            if (!drawWildSpriteFooted(draw, tex,
                    ImVec2(center.x, center.y + 6.0f * zoom_),
                    44.0f * zoom_, 44.0f * zoom_)) {
                draw->AddCircleFilled(toIm(center), 5.0f * zoom_,
                    IM_COL32(168, 120, 180, 255));
            }
            continue;
        }
        const ImU32 color = prop.hive ? IM_COL32(224, 184, 82, 255)
            : prop.kind == systems::WildsCellKind::Waystation
                ? IM_COL32(190, 180, 160, 255)
                : IM_COL32(128, 196, 124, 255);
        draw->AddCircleFilled(toIm(center), 5.0f * zoom_, color);
        draw->AddCircle(toIm(center), 7.0f * zoom_, IM_COL32(20, 24, 20, 220), 0, 1.0f);
    }

    for (int cellIndex : visibleCells) {
        const int x = cellIndex % map_.width;
        const int y = cellIndex / map_.width;
        const auto* cell = map_.cell(x, y);
        if (cell == nullptr) continue;
        if (cell->kind == systems::WildsCellKind::Exit)
            draw->AddCircleFilled(toIm(projection_.cellCenterScreen(x, y)),
                6.0f * zoom_, IM_COL32(232, 184, 75, 255));
    }

    // Real simulated visitors stand where the NPC schedule put them.
    auto& npcHitCandidates = npcHitCandidatesScratch_;
    npcHitCandidates.clear();
    if (npcHitCandidates.capacity() < visitors_.size() + beasts_.size())
        npcHitCandidates.reserve(visitors_.size() + beasts_.size());
    {
        const auto& freeCells = freeCells_;
        if (!freeCells.empty()) {
            int ordinal = 0;
            for (const auto* npc : visitors_) {
                std::size_t hash = 1469598103934665603ull;
                for (const unsigned char c : npc->persistentId) {
                    hash ^= c;
                    hash *= 1099511628211ull;
                }
                hash += static_cast<std::size_t>(ordinal++) * 11u;
                const auto cell = freeCells[hash % freeCells.size()];
                double visualX = static_cast<double>(cell.x);
                double visualY = static_cast<double>(cell.y);
                if (!visitorMotion_.visualPosition(npc->persistentId, visualX, visualY)) {
                    visualX = static_cast<double>(cell.x);
                    visualY = static_cast<double>(cell.y);
                }
                const TownPoint gridPoint = projection_.cellCenterWorld(
                    static_cast<float>(visualX), static_cast<float>(visualY));
                const TownPoint pos = projection_.worldToScreen(gridPoint);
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
            // Real wild beasts (deterministic actors, attackable); the list is
            // refreshed only when the location, day, or kill set changes.
            if (assets_ != nullptr) {
                for (const auto& beast : beasts_) {
                    double visualX = static_cast<double>(beast.cell.x);
                    double visualY = static_cast<double>(beast.cell.y);
                    if (!session.wildernessActorVisualPosition(beast.actorId,
                            visualX, visualY)) {
                        visualX = static_cast<double>(beast.cell.x);
                        visualY = static_cast<double>(beast.cell.y);
                    }
                    const TownPoint gridPoint = projection_.cellCenterWorld(
                        static_cast<float>(visualX), static_cast<float>(visualY));
                    const TownPoint pos = projection_.worldToScreen(gridPoint);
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
        const systems::WildBeast* hoveredBeast = nullptr;
        for (const auto& beast : beasts_) {
            if (beast.actorId == hoveredId) {
                hoveredBeast = &beast;
                break;
            }
        }
        if (hoveredBeast != nullptr) {
            ImGui::BeginTooltip();
            ImGui::Text("%s", hoveredBeast->name.c_str());
            ImGui::TextDisabled("%s | Tier %d", hoveredBeast->kind.c_str(),
                hoveredBeast->tier);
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
                const auto* prop = visiblePropAt(hoverX, hoverY);
                ImGui::BeginTooltip();
                if (prop != nullptr) {
                    const auto item = session.items().items().find(prop->itemId);
                    ImGui::Text("%s", item == session.items().items().end()
                        ? prop->itemId.c_str() : item->second.name.c_str());
                    ImGui::TextDisabled("%s%s",
                        prop->hive ? "beehive"
                        : prop->itemId == "mushroom" ? "mushroom" : "resource",
                        prop->hidden ? " | revealed" : "");
                    const int distance = std::abs(playerCell().x - prop->x) +
                        std::abs(playerCell().y - prop->y);
                    ImGui::TextDisabled(distance <= 1
                        ? "Click to gather" : "Walk closer to gather");
                } else {
                    ImGui::Text("%s (%d,%d)", cell != nullptr
                        ? kindLabel(cell->kind) : "ground", hoverX, hoverY);
                    if (cell != nullptr && !cell->walkable)
                        ImGui::TextDisabled("Blocked");
                    if (cell != nullptr && cell->kind == systems::WildsCellKind::Water &&
                        session.canFishAtWater())
                        ImGui::TextDisabled("Click to fish here");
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
            cellX >= 0 && cellY >= 0 && cellX < map_.width &&
            cellY < map_.height) {
            bool handled = false;
            const auto* prop = visiblePropAt(cellX, cellY);
            if (prop != nullptr) {
                const int distance = std::abs(playerCell().x - prop->x) +
                    std::abs(playerCell().y - prop->y);
                if (distance <= 1) {
                    if (session.state().activity.active) {
                        session.setStatus("Stop the current activity first.");
                    } else {
                        std::string gatherMessage;
                        session.gatherWorldResource(prop->nodeId, gatherMessage);
                        session.setStatus(gatherMessage);
                    }
                    handled = true;
                }
            }
            const auto* cell = map_.cell(cellX, cellY);
            if (!handled && cell != nullptr &&
                cell->kind == systems::WildsCellKind::Water &&
                session.canFishAtWater()) {
                std::string fishMessage;
                session.fishAtWater(fishMessage);
                session.setStatus(fishMessage);
                handled = true;
            }
            if (!handled && map_.walkable(cellX, cellY))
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
        if ((dx != 0 || dy != 0) &&
            (!walk_.active() || session.hasPendingAttackApproach())) {
            const auto player = playerCell();
            if (map_.walkable(player.x + dx, player.y + dy))
                startWalkTo(session, {player.x + dx, player.y + dy});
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
    ImGui::TextDisabled("Click the ground to walk. Click a person to talk. WASD moves. Wheel zooms. Middle-drag looks around; walk to recenter.");
    ImGui::Separator();

    ImGui::TextColored(tokens::Success, "Visitors");
    const auto& visitors = visitors_;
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
        const auto& beasts = beasts_;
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

    ImGui::TextColored(tokens::Success, "Nearby resources");
    bool anyProp = false;
    if (session.hasWildernessArea()) {
        const auto& wilderness = session.currentWildernessArea();
        for (const auto& node : wilderness.resources) {
            if (node.hidden && !session.isResourceRevealed(node.nodeId)) continue;
            const int distance = std::abs(player.x - node.x) +
                std::abs(player.y - node.y);
            if (distance > 6) continue;
            anyProp = true;
            const auto item = session.items().items().find(node.itemId);
            const std::string name = item == session.items().items().end()
                ? node.itemId : item->second.name;
            ImGui::PushID(node.nodeId.c_str());
            ImGui::Text("%s (%d,%d)%s", name.c_str(), node.x, node.y,
                node.hidden ? " [revealed]" : "");
            ImGui::SameLine();
            const bool close = distance <= 1;
            ImGui::BeginDisabled(!close || session.state().activity.active);
            if (ImGui::SmallButton(node.kind == "hive" ? "Tend bees" : "Gather")) {
                std::string gatherMessage;
                session.gatherWorldResource(node.nodeId, gatherMessage);
                session.setStatus(gatherMessage);
            }
            ImGui::EndDisabled();
            if (!close) {
                ImGui::SameLine();
                ImGui::TextDisabled("walk closer");
            }
            ImGui::PopID();
        }
    }
    if (!anyProp) ImGui::TextDisabled("Nothing visible nearby. Walk closer or scan for hidden nodes.");
    if (session.canFishAtWater()) {
        ImGui::BeginDisabled(session.state().activity.active);
        if (ImGui::Button("Fish here (2h)##wilds-fish", ImVec2(-1.0f, 0.0f))) {
            std::string fishMessage;
            session.fishAtWater(fishMessage);
            session.setStatus(fishMessage);
        }
        ImGui::EndDisabled();
    } else {
        ImGui::TextDisabled("Stand beside water to fish.");
    }
    ImGui::BeginDisabled(session.state().activity.active);
    if (ImGui::Button("Scan with Divine Sense##wilds-scan", ImVec2(-1.0f, 0.0f))) {
        std::string scanMessage;
        session.divineSenseScan(scanMessage);
        session.setStatus(scanMessage);
    }
    ImGui::EndDisabled();
    ImGui::Separator();

    ImGui::TextColored(tokens::Success, "Lairs");
    if (session.hasWildernessArea()) {
        const auto& wilderness = session.currentWildernessArea();
        if (wilderness.lairs.empty()) ImGui::TextDisabled("No lairs in this area.");
        for (const auto& lair : wilderness.lairs) {
            ImGui::PushID(lair.id.c_str());
            ImGui::Text("%s (%d,%d)", lair.name.c_str(), lair.x, lair.y);
            ImGui::SameLine();
            if (ImGui::SmallButton("Assault")) {
                std::string assaultMessage;
                session.assaultWildernessLair(lair.id, assaultMessage);
                session.setStatus(assaultMessage);
            }
            ImGui::PopID();
        }
    }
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
    {
        const bool locked = session.state().activity.active ||
            session.sparringBoutActive();
        ImGui::BeginDisabled(locked);
        if (ImGui::Button("Make camp (light a fire)##wilds-camp")) {
            std::string campMessage;
            session.makeCamp(campMessage);
            session.setStatus(campMessage);
        }
        ImGui::EndDisabled();
        if (session.nearbyFireId().empty()) {
            if (session.character().inventory.stackFor("tinderbox") == nullptr)
                ImGui::TextDisabled("A tinderbox is needed to light a fire.");
        } else {
            ImGui::TextDisabled("A %s is within reach.", session.nearbyFireName().c_str());
        }
    }
    if (ImGui::Button("Camp here (sleep outside)")) {
        core::Command command;
        command.type = core::CommandType::BeginActivity;
        command.activityKind = core::ActivityKind::Sleep;
        command.locationId = session.state().currentTownId;
        command.amount = 8.0;
        session.setStatus(session.execute(command).message);
    }
    ImGui::BeginDisabled(session.state().activity.active ||
        session.sparringBoutActive());
    if (ImGui::Button("Return to town")) {
        core::Command command;
        command.type = core::CommandType::LeaveLocation;
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("All road, waystation, cooking, trap, and look-for actions stay in the Routes drawer.");
    ImGui::EndChild();
}

} // namespace terra::ui
