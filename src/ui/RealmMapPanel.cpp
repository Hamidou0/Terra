#include "RealmMapPanel.h"

#include "Theme.h"
#include "components/Widgets.h"
#include "theme/Tokens.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace terra::ui {
namespace {

ImVec2 toIm(TownPoint point) { return ImVec2(point.x, point.y); }

ImU32 terrainColor(const std::string& kind, bool nearWater) {
    if (nearWater) return IM_COL32(54, 82, 104, 255);
    if (kind == "forest") return IM_COL32(48, 76, 54, 255);
    if (kind == "fields" || kind == "garden") return IM_COL32(96, 96, 60, 255);
    if (kind == "riverbank") return IM_COL32(70, 100, 92, 255);
    if (kind == "cliffside" || kind == "peak") return IM_COL32(94, 88, 76, 255);
    if (kind == "spirit_spring") return IM_COL32(64, 102, 112, 255);
    if (kind == "road") return IM_COL32(92, 84, 66, 255);
    return IM_COL32(66, 88, 62, 255);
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

const app::GameSession::TravelMapNode* findNode(
    const std::vector<app::GameSession::TravelMapNode>& nodes,
    const std::string& id) {
    for (const auto& node : nodes)
        if (node.id == id) return &node;
    return nullptr;
}

} // namespace

void RealmMapPanel::draw(app::GameSession& session, float width, float height) {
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

void RealmMapPanel::drawMap(app::GameSession& session, float width, float height) {
    const auto nodes = session.travelMapNodes();
    ImGui::BeginChild("##realm-map", ImVec2(width, std::max(300.0f, height - 6.0f)),
        ImGuiChildFlags_Borders);
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const ImVec2 canvasSize(std::max(1.0f, available.x), std::max(1.0f, available.y));
    ImGui::InvisibleButton("##realm-canvas", canvasSize,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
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
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f)
        zoom_ = std::clamp(zoom_ + ImGui::GetIO().MouseWheel * 0.08f, 0.35f, 2.2f);
    if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        pan_.x += ImGui::GetIO().MouseDelta.x;
        pan_.y += ImGui::GetIO().MouseDelta.y;
    }
    projection_.origin = {canvasPos.x, canvasPos.y};
    projection_.pan = pan_;
    projection_.zoom = zoom_;

    draw->AddRectFilled(canvasPos,
        ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
        IM_COL32(14, 18, 18, 255), 6.0f);

    const auto kindNear = [&nodes, &session](int gx, int gy) {
        std::string kind;
        int best = 999;
        for (const auto& node : nodes) {
            if (node.kind == "town" || node.kind == "site") continue;
            const int distance = std::abs(node.gridX - gx) + std::abs(node.gridY - gy);
            if (distance <= 2 && distance < best) {
                best = distance;
                const auto* location = session.data().location(node.id);
                kind = location != nullptr ? location->kind : node.kind;
            }
        }
        return kind;
    };

    for (int y = 0; y < app::GameSession::MapGridRows; ++y) {
        for (int x = 0; x < app::GameSession::MapGridCols; ++x) {
            TownPoint quad[4];
            projection_.cellQuadScreen(x, y, quad);
            const std::string kind = kindNear(x, y);
            const bool nearWater = kind == "riverbank" || kind == "spirit_spring";
            draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                toIm(quad[3]), terrainColor(kind, nearWater));
            if (((x + y) & 1) == 0)
                draw->AddQuadFilled(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]),
                    toIm(quad[3]), IM_COL32(0, 0, 0, 14));
            draw->AddQuad(toIm(quad[0]), toIm(quad[1]), toIm(quad[2]), toIm(quad[3]),
                IM_COL32(20, 26, 22, 70), 1.0f);
        }
    }

    // Terrain dressing: forest crowns, rocky peaks, and spring pools.
    for (const auto& node : nodes) {
        if (node.kind == "town" || node.kind == "site") continue;
        const auto* location = session.data().location(node.id);
        if (location == nullptr) continue;
        const ImVec2 pos = toIm(projection_.cellCenterScreen(node.gridX, node.gridY));
        const float s = zoom_;
        if (location->kind == "forest") {
            for (int i = 0; i < 3; ++i) {
                const float dx = static_cast<float>(i - 1) * 10.0f * s;
                const float height = (11.0f + static_cast<float>(i % 2) * 3.0f) * s;
                draw->AddTriangleFilled(
                    ImVec2(pos.x + dx - 6.0f * s, pos.y + 6.0f * s),
                    ImVec2(pos.x + dx + 6.0f * s, pos.y + 6.0f * s),
                    ImVec2(pos.x + dx, pos.y + 6.0f * s - height),
                    IM_COL32(32, 58, 40, 210));
            }
        } else if (location->kind == "cliffside" || location->kind == "peak") {
            draw->AddTriangleFilled(
                ImVec2(pos.x - 13.0f * s, pos.y + 7.0f * s),
                ImVec2(pos.x + 13.0f * s, pos.y + 7.0f * s),
                ImVec2(pos.x + 1.0f * s, pos.y - 17.0f * s),
                IM_COL32(118, 112, 100, 220));
            draw->AddTriangleFilled(
                ImVec2(pos.x + 1.0f * s, pos.y - 17.0f * s),
                ImVec2(pos.x + 9.0f * s, pos.y - 7.0f * s),
                ImVec2(pos.x + 1.0f * s, pos.y + 2.0f * s),
                IM_COL32(152, 146, 132, 210));
        } else if (location->kind == "spirit_spring") {
            draw->AddEllipseFilled(pos, ImVec2(17.0f * s, 9.0f * s),
                IM_COL32(84, 146, 172, 230), 0.0f, 24);
            draw->AddEllipse(pos, ImVec2(17.0f * s, 9.0f * s),
                IM_COL32(156, 212, 222, 190), 0.0f, 24, 1.2f);
        }
    }

    // A soft cloud wash and mountain border frame the atlas.
    const ImU32 cloud = IM_COL32(150, 162, 150, 10);
    draw->AddCircleFilled(ImVec2(canvasPos.x + canvasSize.x * 0.10f,
        canvasPos.y + canvasSize.y * 0.16f), 80.0f * zoom_, cloud, 32);
    draw->AddCircleFilled(ImVec2(canvasPos.x + canvasSize.x * 0.88f,
        canvasPos.y + canvasSize.y * 0.86f), 96.0f * zoom_, cloud, 32);
    {
        const ImVec2 top = toIm(projection_.worldToScreen(
            projection_.gridVertexWorld(0, 0)));
        const ImVec2 right = toIm(projection_.worldToScreen(
            projection_.gridVertexWorld(app::GameSession::MapGridCols, 0)));
        const ImVec2 bottom = toIm(projection_.worldToScreen(
            projection_.gridVertexWorld(app::GameSession::MapGridCols,
                app::GameSession::MapGridRows)));
        const ImVec2 left = toIm(projection_.worldToScreen(
            projection_.gridVertexWorld(0, app::GameSession::MapGridRows)));
        const ImU32 border = IM_COL32(150, 128, 80, 90);
        draw->AddLine(top, right, border, 1.5f);
        draw->AddLine(right, bottom, border, 1.5f);
        draw->AddLine(bottom, left, border, 1.5f);
        draw->AddLine(left, top, border, 1.5f);
    }

    // Roads between towns.
    for (const auto& town : session.data().towns()) {
        const auto* a = findNode(nodes, town.id);
        if (a == nullptr) continue;
        for (const auto& [otherId, hours] : town.travelHours) {
            (void)hours;
            if (town.id >= otherId) continue;
            const auto* b = findNode(nodes, otherId);
            if (b == nullptr) continue;
            const TownPoint pa = projection_.cellCenterScreen(a->gridX, a->gridY);
            const TownPoint pb = projection_.cellCenterScreen(b->gridX, b->gridY);
            const bool onJourney = (!session.state().roadSegmentFromTown.empty() &&
                ((town.id == session.state().roadSegmentFromTown &&
                  otherId == session.state().roadSegmentToTown) ||
                 (town.id == session.state().roadSegmentToTown &&
                  otherId == session.state().roadSegmentFromTown)));
            draw->AddLine(toIm(pa), toIm(pb),
                onJourney ? IM_COL32(232, 184, 75, 230)
                          : IM_COL32(120, 140, 130, 160),
                onJourney ? 3.0f : 1.4f);
        }
    }

    // Nearby-ground links.
    for (const auto& node : nodes) {
        if (node.kind == "town" || node.kind == "site") continue;
        const auto* townNode = findNode(nodes, node.townId);
        if (townNode == nullptr) continue;
        const TownPoint a = projection_.cellCenterScreen(townNode->gridX, townNode->gridY);
        const TownPoint b = projection_.cellCenterScreen(node.gridX, node.gridY);
        draw->AddLine(toIm(a), toIm(b), IM_COL32(100, 150, 128, 110), 1.0f);
    }

    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const app::GameSession::TravelMapNode* hoveredNode = nullptr;
    float bestDistance = 1.0e9f;
    const double now = ImGui::GetTime();

    for (const auto& node : nodes) {
        const TownPoint center = projection_.cellCenterScreen(node.gridX, node.gridY);
        const ImVec2 pos = toIm(center);
        const bool isTown = node.kind == "town";
        const float radius = (isTown ? 12.0f : 7.0f) * zoom_;
        const ImU32 color = nodeColor(node);
        if (node.current) {
            const float pulse = 3.0f + static_cast<float>(std::sin(now * 2.0)) * 2.0f;
            draw->AddCircle(pos, radius + 5.0f * zoom_ + pulse,
                IM_COL32(232, 184, 75, 220), 24, 1.5f);
        }
        if (node.id == selectedNodeId_)
            draw->AddCircle(pos, radius + 5.0f * zoom_,
                IM_COL32(232, 184, 75, 255), 24, 1.5f);
        if (isTown)
            draw->AddCircleFilled(pos, radius, color);
        else
            draw->AddQuadFilled(ImVec2(pos.x, pos.y - radius), ImVec2(pos.x + radius, pos.y),
                ImVec2(pos.x, pos.y + radius), ImVec2(pos.x - radius, pos.y), color);
        draw->AddCircleFilled(pos, 2.0f * zoom_, IM_COL32(18, 22, 20, 220));
        if (isTown || zoom_ >= 0.8f) {
            const std::string label = node.current ? node.label + " (you)" : node.label;
            draw->AddText(ImVec2(pos.x + radius + 4.0f, pos.y - 7.0f),
                isTown ? IM_COL32(235, 230, 215, 255)
                       : (node.discovered ? IM_COL32(170, 176, 168, 220)
                                          : IM_COL32(120, 124, 118, 190)),
                label.c_str());
        }
        const float distance = std::hypot(mouse.x - pos.x, mouse.y - pos.y);
        if (distance < radius * 2.8f && distance < bestDistance) {
            bestDistance = distance;
            hoveredNode = &node;
        }
    }

    if (session.state().transit.active) {
        const auto* from = findNode(nodes, session.state().transit.fromId);
        const auto* to = findNode(nodes, session.state().transit.toId);
        if (from != nullptr && to != nullptr && session.state().transit.totalMinutes > 0) {
            const float fraction = static_cast<float>(
                session.state().transit.traveledMinutes) /
                static_cast<float>(session.state().transit.totalMinutes);
            const TownPoint a = projection_.cellCenterScreen(from->gridX, from->gridY);
            const TownPoint b = projection_.cellCenterScreen(to->gridX, to->gridY);
            const ImVec2 here(a.x + (b.x - a.x) * fraction,
                a.y + (b.y - a.y) * fraction);
            draw->AddCircleFilled(here, 6.0f * zoom_, IM_COL32(232, 184, 75, 255));
            draw->AddText(ImVec2(here.x + 9.0f, here.y - 6.0f),
                IM_COL32(232, 184, 75, 255), "traveler");
        }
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

    if (hoveredNode != nullptr && hovered) {
        ImGui::BeginTooltip();
        ImGui::Text("%s", hoveredNode->label.c_str());
        ImGui::TextDisabled("%s%s", hoveredNode->kind.c_str(),
            hoveredNode->current ? " | you are here" : "");
        if (hoveredNode->kind == "town") {
            int townsfolk = 0;
            for (const auto& npc : session.state().world.npcs)
                if (npc.alive && npc.settlementId == hoveredNode->id) ++townsfolk;
            ImGui::TextDisabled("%d townsfolk", townsfolk);
        }
        if (hoveredNode->kind == "town" && !hoveredNode->current) {
            for (const auto& town : session.data().towns()) {
                if (town.id != session.state().currentTownId) continue;
                const auto found = town.travelHours.find(hoveredNode->id);
                if (found != town.travelHours.end())
                    ImGui::TextDisabled("Road: %s",
                        formatDuration(static_cast<double>(found->second)).c_str());
            }
        }
        ImGui::EndTooltip();
    }

    if (clicked) {
        if (hoveredNode != nullptr) selectedNodeId_ = hoveredNode->id;
    }
    ImGui::TextDisabled("Wheel: zoom | middle-drag: pan | click a node to inspect");
    ImGui::EndChild();
}

void RealmMapPanel::drawInspector(app::GameSession& session) {
    ImGui::BeginChild("##realm-inspector", ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    const auto nodes = session.travelMapNodes();
    const auto* selected = selectedNodeId_.empty() ? nullptr
        : findNode(nodes, selectedNodeId_);
    if (selected == nullptr) {
        ImGui::TextDisabled("Select a place on the atlas to inspect it.");
        ImGui::Separator();
        ImGui::TextDisabled("The atlas shows all terrain. Unvisited ground is marked Unknown; hidden sites appear only when discovered.");
        ImGui::EndChild();
        return;
    }
    const char* kindLabel = selected->kind == "town" ? "settlement"
        : selected->kind == "waystation" ? "waystation"
        : selected->kind == "site" ? "hidden site" : "nearby ground";
    ImGui::TextColored(tokens::Gold500, "%s", selected->label.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %s", kindLabel);
    if (selected->current) {
        ImGui::TextDisabled("You are here.");
        ImGui::EndChild();
        return;
    }
    const auto& state = session.state();
    const bool sameTown = selected->townId == state.currentTownId;
    const bool validKind = selected->kind == "town" || selected->kind == "location" ||
        selected->kind == "waystation" || selected->kind == "site";
    const bool enabled = !state.activity.active && !state.transit.active && validKind;
    const char* reason = nullptr;
    if (state.activity.active) reason = "Stop the current activity first.";
    else if (state.transit.active) reason = "You are already on the road.";
    else if (!validKind) reason = "This place cannot be entered from here.";
    else if (!sameTown && selected->kind != "town")
        reason = "Travel to that town before entering its wilds.";
    ImGui::BeginDisabled(!enabled);
    if (ImGui::Button("Travel", ImVec2(140.0f, 0.0f))) {
        core::Command command;
        if (selected->kind == "town") {
            command.type = core::CommandType::TravelToTown;
            command.locationId = selected->id;
        } else if (selected->kind == "location" || selected->kind == "waystation") {
            command.type = core::CommandType::TravelToLocation;
            command.targetId = selected->id;
        } else {
            command.type = core::CommandType::EnterHiddenSite;
            command.targetId = selected->id;
        }
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();
    if (!enabled && reason != nullptr) ImGui::TextDisabled("%s", reason);
    if (selected->kind == "town") {
        int roadHours = 4;
        for (const auto& town : session.data().towns()) {
            if (town.id != state.currentTownId) continue;
            const auto found = town.travelHours.find(selected->id);
            if (found != town.travelHours.end()) roadHours = found->second;
        }
        ImGui::TextDisabled("Road: %s before weather and mount factors.",
            formatDuration(static_cast<double>(roadHours)).c_str());
    }
    if (selected->kind == "site") {
        ImGui::TextDisabled("A discovered hidden site. Enter it from here or its wilds entrance.");
    }
    ImGui::Separator();
    ImGui::TextDisabled("Use the Routes drawer for distant-city and nearby-ground lists.");
    ImGui::EndChild();
}

} // namespace terra::ui
