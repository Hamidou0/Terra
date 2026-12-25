#include "systems/IngredientPool.h"
#include "WorldScreen.h"
#include "WorldScreenInternal.h"

#include "ItemFilter.h"
#include "ItemListWidget.h"
#include "Theme.h"
#include "components/Modal.h"
#include "components/Panel.h"
#include "components/Widgets.h"
#include "theme/Assets.h"
#include "theme/Fonts.h"
#include "theme/Tokens.h"
#include "visuals/BiomeLook.h"
#include "systems/OrganizationSystem.h"
#include "systems/MarketEngine.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace terra::ui {
namespace {


std::string activityLabel(app::GameSession& session, const core::ActivityState& activity) {
    if (activity.kind == core::ActivityKind::Activity) {
        if (const auto* definition = findActivity(session.data(), activity.targetId))
            return definition->name;
    }
    if (activity.kind == core::ActivityKind::CombatStyleTraining) {
        if (const auto* style = session.data().combatStyle(activity.targetId))
            return style->name + " training";
    }
    if (activity.kind == core::ActivityKind::MaterialStudy) return "Material study";
    if (activity.kind == core::ActivityKind::TechniqueTraining) return "Technique training";
    if (activity.kind == core::ActivityKind::AffinityStudy) return "Affinity study";
    if (activity.kind == core::ActivityKind::Meditation) return "Meditation";
    if (activity.kind == core::ActivityKind::Sleep) return "Sleep";
    if (activity.kind == core::ActivityKind::Wait) return "Wait";
    return core::activityKindId(activity.kind);
}

const char* townEventEffectSummary(const std::string& kind) {
    if (kind == "bandits") return "Roads are unsafe; guard work pays better and healing/gear cost more.";
    if (kind == "beast") return "Travel is risky; food and healing supplies cost more.";
    if (kind == "epidemic") return "Sickness spreads; healing supplies cost more and services may lapse.";
    if (kind == "shortage") return "Shelves are thinning and prices climb.";
    if (kind == "merchant") return "A merchant caravan brings fresh stock and better prices.";
    if (kind == "festival") return "Crowds fill the streets; market goods cost a little more.";
    return "";
}

bool isTradeBuilding(const registry::TownBuildingDefinition& building) {
    return building.serviceType == "general_store" || building.serviceType == "armory" ||
        building.serviceType == "armorer" || building.serviceType == "weaponsmith" ||
        building.serviceType == "library" || building.serviceType == "alchemist" ||
        building.serviceType == "market" || building.serviceType == "spirit_market" ||
        building.serviceType == "spirit_forge" || building.serviceType == "method_shop" ||
        building.serviceType == "spirit_vendor" || building.serviceType == "clinic" ||
        building.serviceType == "tavern";
}

void dottedLine(ImDrawList* draw, ImVec2 from, ImVec2 to, ImU32 color,
                float spacing = 7.0f, float radius = 1.3f) {
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.001f) return;
    const float ux = dx / length;
    const float uy = dy / length;
    for (float travelled = 0.0f; travelled < length; travelled += spacing) {
        draw->AddCircleFilled(ImVec2(from.x + ux * travelled, from.y + uy * travelled),
            radius, color);
    }
}

void drawTownGlyph(ImDrawList* draw, ImVec2 center, float radius, ImU32 color) {
    const float r = radius;
    draw->AddRectFilled(ImVec2(center.x - r * 0.72f, center.y - r * 0.05f),
        ImVec2(center.x + r * 0.72f, center.y + r * 0.62f), color);
    draw->AddTriangleFilled(ImVec2(center.x - r * 0.95f, center.y - r * 0.05f),
        ImVec2(center.x + r * 0.95f, center.y - r * 0.05f),
        ImVec2(center.x, center.y - r * 0.78f), color);
    draw->AddRectFilled(ImVec2(center.x - r * 0.42f, center.y - r * 0.52f),
        ImVec2(center.x + r * 0.42f, center.y - r * 0.05f), color);
    draw->AddTriangleFilled(ImVec2(center.x - r * 0.58f, center.y - r * 0.52f),
        ImVec2(center.x + r * 0.58f, center.y - r * 0.52f),
        ImVec2(center.x, center.y - r * 1.05f), color);
    draw->AddRectFilled(ImVec2(center.x - r * 0.16f, center.y + r * 0.22f),
        ImVec2(center.x + r * 0.16f, center.y + r * 0.62f), IM_COL32(16, 20, 20, 255));
}

void drawWaystationGlyph(ImDrawList* draw, ImVec2 center, float radius, ImU32 color) {
    const float r = radius;
    draw->AddRectFilled(ImVec2(center.x - r * 0.5f, center.y - r * 0.25f),
        ImVec2(center.x + r * 0.5f, center.y + r * 0.55f), color, r * 0.12f);
    draw->AddTriangleFilled(ImVec2(center.x - r * 0.72f, center.y - r * 0.25f),
        ImVec2(center.x + r * 0.72f, center.y - r * 0.25f),
        ImVec2(center.x, center.y - r * 0.85f), color);
    draw->AddLine(ImVec2(center.x, center.y - r * 0.85f),
        ImVec2(center.x, center.y - r * 1.15f), color, 1.2f);
}

void drawLocationGlyph(ImDrawList* draw, ImVec2 center, float radius, ImU32 color) {
    const float r = radius;
    draw->AddCircle(center, r * 0.72f, color, 16, 1.4f);
    draw->AddCircleFilled(center, r * 0.22f, color);
    draw->AddLine(ImVec2(center.x, center.y + r * 0.72f),
        ImVec2(center.x, center.y + r * 1.05f), color, 1.2f);
}

void drawSiteGlyph(ImDrawList* draw, ImVec2 center, float radius, ImU32 color) {
    const float r = radius;
    draw->AddQuadFilled(ImVec2(center.x, center.y - r), ImVec2(center.x + r * 0.8f, center.y),
        ImVec2(center.x, center.y + r), ImVec2(center.x - r * 0.8f, center.y), color);
    draw->AddQuad(ImVec2(center.x, center.y - r * 0.55f),
        ImVec2(center.x + r * 0.45f, center.y),
        ImVec2(center.x, center.y + r * 0.55f),
        ImVec2(center.x - r * 0.45f, center.y), IM_COL32(16, 20, 20, 220), 1.0f, 0);
}

void drawCompassRose(ImDrawList* draw, ImVec2 center, float radius) {
    const ImU32 line = IM_COL32(180, 170, 140, 70);
    const ImU32 gold = IM_COL32(201, 162, 83, 150);
    draw->AddCircle(center, radius, line, 24, 1.0f);
    draw->AddCircle(center, radius * 0.68f, line, 24, 1.0f);
    draw->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius), line, 1.0f);
    draw->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y), line, 1.0f);
    draw->AddTriangleFilled(ImVec2(center.x, center.y - radius * 0.8f),
        ImVec2(center.x - 4.0f, center.y), ImVec2(center.x + 4.0f, center.y), gold);
    draw->AddText(ImVec2(center.x - 3.0f, center.y - radius - 16.0f), gold, "N");
}

void drawMapTerrain(ImDrawList* draw, ImVec2 origin, float width, float height) {
    // Faint rivers.
    draw->AddBezierCubic(ImVec2(origin.x - 30.0f, origin.y + height * 0.24f),
        ImVec2(origin.x + width * 0.28f, origin.y + height * 0.08f),
        ImVec2(origin.x + width * 0.56f, origin.y + height * 0.48f),
        ImVec2(origin.x + width + 30.0f, origin.y + height * 0.36f),
        IM_COL32(90, 140, 128, 30), 2.0f);
    draw->AddBezierCubic(ImVec2(origin.x - 30.0f, origin.y + height * 0.72f),
        ImVec2(origin.x + width * 0.22f, origin.y + height * 0.58f),
        ImVec2(origin.x + width * 0.70f, origin.y + height * 0.86f),
        ImVec2(origin.x + width + 30.0f, origin.y + height * 0.66f),
        IM_COL32(90, 140, 128, 22), 1.5f);

    // Mountain clusters.
    for (int cluster = 0; cluster < 3; ++cluster) {
        const float cx = origin.x + width * (0.18f + static_cast<float>(cluster) * 0.32f);
        const float cy = origin.y + height * (0.80f - static_cast<float>(cluster) * 0.05f);
        for (int index = 0; index < 5; ++index) {
            const float x = cx + static_cast<float>(index - 2) * 18.0f;
            const float peak = 20.0f + static_cast<float>(index % 3) * 9.0f;
            draw->AddTriangleFilled(ImVec2(x - 16.0f, cy), ImVec2(x + 16.0f, cy),
                ImVec2(x, cy - peak), IM_COL32(100, 120, 108, 26));
        }
    }

    // Cloud washes toward the edges.
    const ImU32 cloud = IM_COL32(150, 160, 150, 12);
    draw->AddCircleFilled(ImVec2(origin.x + width * 0.10f, origin.y + height * 0.12f), 80.0f, cloud, 32);
    draw->AddCircleFilled(ImVec2(origin.x + width * 0.20f, origin.y + height * 0.08f), 60.0f, cloud, 32);
    draw->AddCircleFilled(ImVec2(origin.x + width * 0.86f, origin.y + height * 0.90f), 90.0f, cloud, 32);
}

} // namespace

WorldScreen::WorldScene WorldScreen::autoScene(
    const app::GameSession& session) const {
    if (!session.townSpace().currentBuildingId.empty()) return WorldScene::Interior;
    if (session.state().transit.active) return WorldScene::Transit;
    return WorldScene::Local;
}

void WorldScreen::switchScene(WorldScene scene) {
    scene_ = scene;
}

void WorldScreen::draw(app::GameSession& session, app::AppScreen& screen,
                       const Assets& assets) {
    assets_ = &assets;
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    if (lastSessionGeneration_ != session.sessionGeneration()) {
        // A new run or load must not retain any old selections, NPC dialogs,
        // map population caches, or property overlays from the previous game.
        *this = WorldScreen{};
        assets_ = &assets;
        lastSessionGeneration_ = session.sessionGeneration();
    }

    beginMainScreen("The World");
    const WorldScene automatic = autoScene(session);
    if (automatic != lastAutoScene_) {
        scene_ = automatic;
        lastAutoScene_ = automatic;
    }
    // Entering a place from the atlas (generated wilderness or authored
    // wilds) lands in the unified Local view instead of stranding the
    // player on the atlas. Leaving a place (walking the region from
    // inside) deliberately stays on the atlas for continued navigation.
    {
        const bool enteredLocal =
            (!wasInLocalArea_ && session.state().inLocalArea) ||
            (wasLocationId_.empty() && !session.state().currentLocationId.empty());
        if (enteredLocal && automatic == WorldScene::Local)
            scene_ = WorldScene::Local;
        wasInLocalArea_ = session.state().inLocalArea;
        wasLocationId_ = session.state().currentLocationId;
    }
    if (session.state().pendingLoot.active && !lootWasActive_)
        lootOpen_ = true;
    lootWasActive_ = session.state().pendingLoot.active;

    drawHud(session, screen);
    drawSceneToolbar(session);
    // Keep the dock pinned to the bottom of the window. The scene body scrolls
    // inside its own child so tall panels (town map, wilds, interiors) can never
    // push the dock or the selected-building actions off-screen.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float dockHeight = ImGui::GetFrameHeightWithSpacing() +
        style.ItemSpacing.y * 2.0f + 2.0f;
    ImGui::BeginChild("##world-scene-body", ImVec2(0.0f, -dockHeight),
        ImGuiChildFlags_None, ImGuiWindowFlags_None);
    drawScene(session, screen);
    ImGui::Separator();
    drawActiveActivity(session);
    ImGui::EndChild();
    drawDock(session);
    drawLedger(session);
    drawRoutes(session);
    drawLootModal(session);
    if (session.presentPropertyId() != lastPresentPropertyId_) {
        lastPresentPropertyId_ = session.presentPropertyId();
        propertyViewOpen_ = !lastPresentPropertyId_.empty();
    }
    if (propertyViewOpen_ && !session.presentPropertyId().empty() &&
        session.atProperty(session.presentPropertyId()))
        drawPropertyView(session);
    // Farm overlays are drawn at the top level after the scene/property
    // windows so an opened farm panel is never buried behind the town or
    // interior view (including when opened from a property's Home panel).
    farmPanel_.draw(session, assets_);
    if (npcDetailOpen_) drawNpcDetail(session);
    else if (backgroundDetailOpen_) drawBackgroundNpcDetail(session);
    else if (beastDetailOpen_) drawBeastDetail(session);
    firePanel_.draw(session);
    ImGui::End();
}

void WorldScreen::drawHud(app::GameSession& session, app::AppScreen& screen) {
    const auto& state = session.state();
    const auto& character = session.character();
    const auto* town = session.towns().town(state.currentTownId);
    const auto* location = session.playerLocation();
    const double hourValue = std::fmod(state.hoursIntoDay, 24.0);
    const int hour = static_cast<int>(std::floor(hourValue));
    const int minute = static_cast<int>((hourValue - hour) * 60.0);
    static const char* seasons[] = {"Spring", "Summer", "Autumn", "Winter"};
    const long long dayOfYear = ((state.world.day % 360) + 360) % 360;
    const int season = static_cast<int>(dayOfYear / 90);
    const long long displayDay = state.world.day + 1;

    std::string breadcrumb = "Realm";
    if (town != nullptr) breadcrumb += " > " + town->name;
    if (state.inLocalArea) breadcrumb += " > " + session.localArea().name;
    else if (location != nullptr) breadcrumb += " > " + location->name;
    else if (state.townSpace.contains(state.currentTownId) &&
             !state.townSpace.at(state.currentTownId).currentBuildingId.empty())
        breadcrumb += " > Interior";
    ImGui::TextColored(tokens::Gold500, "%s", breadcrumb.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| Day %lld %02d:%02d | %s | %s | Age %d",
        displayDay, hour, minute, seasons[season],
        [&state, &session]() {
            if (!state.currentLocationId.empty()) {
                if (const auto* location = session.playerLocation())
                    return location->kind.c_str();
            }
            const auto pulse = state.townPulse.find(state.currentTownId);
            if (pulse != state.townPulse.end() && !pulse->second.weatherKind.empty())
                return pulse->second.weatherKind.c_str();
            return "clear";
        }(),
        character.age);
    ImGui::SameLine();
    ImGui::TextDisabled("| Qi %.2f", session.currentAmbientDensity());
    if (session.playerJob().active) {
        const auto* job = findActivity(session.data(), session.playerJob().jobId);
        ImGui::SameLine();
        ImGui::TextDisabled("| Job: %s (%02d:00-%02d:00, standing %d)",
            job != nullptr ? job->name.c_str() : session.playerJob().jobId.c_str(),
            session.playerJob().shiftStartHour, session.playerJob().shiftEndHour,
            session.playerJob().standing);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Situation##world"))
        situationOpen_ = true;
    if (!session.status().empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("| %s", session.status().c_str());
    }
    if (session.hasPendingBattle()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("A fight is upon you!##world"))
            situationOpen_ = true;
    } else if (state.witnessPursuit.active) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Witnesses scattering!##world"))
            situationOpen_ = true;
    } else {
        const auto pulse = state.townPulse.find(state.currentTownId);
        if (pulse != state.townPulse.end() && pulse->second.playerBounty > 0) {
            ImGui::SameLine();
            ImGui::TextColored(tokens::Cinnabar, "Wanted: %d gold",
                pulse->second.playerBounty);
        }
    }

    if (situationOpen_) {
        ImGui::OpenPopup("Situation##world");
        situationOpen_ = false;
    }
    if (ImGui::BeginPopup("Situation##world")) {
        drawHeader(session, screen);
        ImGui::EndPopup();
    }
}

void WorldScreen::drawSceneToolbar(app::GameSession& session) {
    const auto& state = session.state();
    const auto sceneButton = [this](const char* label, WorldScene target, bool enabled) {
        const bool active = scene_ == target;
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button,
                tokens::withAlpha(tokens::Gold500, 0.32f));
            ImGui::PushStyleColor(ImGuiCol_Text, tokens::Ink900);
        }
        ImGui::BeginDisabled(!enabled);
        if (ImGui::Button(label)) switchScene(target);
        ImGui::EndDisabled();
        if (active) ImGui::PopStyleColor(2);
    };
    sceneButton("World##scene", WorldScene::Realm, true);
    ImGui::SameLine();
    sceneButton("Local##scene", WorldScene::Local,
        !state.transit.active && session.townSpace().currentBuildingId.empty());
    if (!session.townSpace().currentBuildingId.empty()) {
        ImGui::SameLine();
        sceneButton("Building##scene", WorldScene::Interior, true);
    }
    ImGui::SameLine();
    if (ImGui::Button("Routes##scene")) {
        routesOpen_ = true;
        ledgerOpen_ = false;
    }
    if (!session.nearbyFireId().empty()) {
        ImGui::SameLine();
        const std::string fireLabel = "Tend " + session.nearbyFireName() +
            "##scene-fire";
        if (ImGui::Button(fireLabel.c_str())) firePanel_.open();
    }
    if (!session.presentPropertyId().empty() &&
        session.atProperty(session.presentPropertyId())) {
        ImGui::SameLine();
        if (ImGui::Button("Home panel##scene")) propertyViewOpen_ = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("| %s",
        scene_ == WorldScene::Realm ? "regional atlas"
        : scene_ == WorldScene::Local ? (state.inLocalArea
            ? session.localArea().name.c_str()
            : !state.currentLocationId.empty() ? "local wilds" : "town")
        : scene_ == WorldScene::Interior ? "interior" : "road");
}

void WorldScreen::drawLocalHeader(app::GameSession& session) {
    // Unified Local view chrome: town streets, generated wilderness, and
    // authored wilds share the same place identity and world-navigation
    // affordances, so the atlas is always one click away from wherever the
    // player stands.
    const auto& state = session.state();
    std::string place;
    std::string detail;
    if (state.inLocalArea) {
        const auto& area = session.localArea();
        place = area.name;
        detail = area.layer + " wilderness";
    } else if (const auto* location = session.playerLocation()) {
        place = location->name;
        detail = location->kind;
    } else if (const auto* town = session.towns().town(state.currentTownId)) {
        place = town->name;
        detail = "town streets";
    } else {
        place = state.currentTownId;
        detail = "town streets";
    }
    ImGui::TextColored(tokens::Gold500, "%s", place.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %s", detail.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("World map##local-world-map"))
        switchScene(WorldScene::Realm);
    ImGui::SameLine();
    if (ImGui::SmallButton("Routes##local-routes")) {
        routesOpen_ = true;
        ledgerOpen_ = false;
    }
}

void WorldScreen::drawMapOverlays(app::GameSession& session) {
    if (ImGui::Checkbox("Resource pools##overlay", &mapOverlayResources_)) {}
    ImGui::SameLine();
    ImGui::Checkbox("Hidden sites##overlay", &mapOverlaySites_);
    ImGui::SameLine();
    ImGui::Checkbox("Town services##overlay", &mapOverlayServices_);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Shows service access without revealing undiscovered sites or hidden nodes.");
    if (!mapOverlayResources_ && !mapOverlaySites_ && !mapOverlayServices_) return;
    const auto& state = session.state();
    if (ImGui::BeginChild("##map-overlay-info", ImVec2(0.0f, 96.0f), ImGuiChildFlags_Borders,
            ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        if (mapOverlayResources_) {
            std::string pools;
            if (const auto* location = session.playerLocation()) {
                for (const auto& poolId : location->gatherPoolIds) {
                    if (!pools.empty()) pools += ", ";
                    pools += poolId;
                }
            } else if (const auto* location = session.data().location(
                    state.inLocalArea ? state.localAreaTownId : state.currentLocationId);
                location != nullptr) {
                for (const auto& poolId : location->gatherPoolIds) {
                    if (!pools.empty()) pools += ", ";
                    pools += poolId;
                }
            }
            ImGui::TextColored(tokens::Gold300, "Resource pools");
            if (!pools.empty()) ImGui::TextDisabled("Local pool hints: %s", pools.c_str());
            else ImGui::TextDisabled("No stable resource pool hints in this area.");
            if (session.hasWildernessArea()) {
                const auto& area = session.currentWildernessArea();
                int hiddenCount = 0;
                int revealedCount = 0;
                std::string known;
                for (const auto& node : area.resources) {
                    if (node.hidden) {
                        ++hiddenCount;
                        if (session.isResourceRevealed(node.nodeId)) {
                            ++revealedCount;
                            const auto item = session.items().items().find(node.itemId);
                            if (!known.empty()) known += ", ";
                            known += item == session.items().items().end()
                                ? node.itemId : item->second.name;
                        }
                        continue;
                    }
                    const auto item = session.items().items().find(node.itemId);
                    if (!known.empty()) known += ", ";
                    known += (item == session.items().items().end() ? node.itemId : item->second.name)
                        + std::string(" (") + std::to_string(static_cast<int>(std::lround(
                            node.abundance * 100.0))) + "%)";
                }
                if (!known.empty()) ImGui::TextDisabled("Known nodes: %s", known.c_str());
                if (hiddenCount > 0)
                    ImGui::TextDisabled("%d hidden rare node(s) sensed; %d revealed with Divine "
                        "Sense. Unrevealed identities stay hidden.", hiddenCount, revealedCount);
            }
        }
        if (mapOverlaySites_) {
            ImGui::TextColored(tokens::Gold300, "Hidden sites");
            int shown = 0;
            for (const auto& site : state.discoveredSites) {
                if (site.townId != state.currentTownId) continue;
                const auto* tmpl = session.data().hiddenSite(site.templateId);
                ImGui::BulletText("%s near %s", tmpl ? tmpl->name.c_str() : site.templateId.c_str(),
                    site.parentId.c_str());
                ++shown;
            }
            if (shown == 0)
                ImGui::TextDisabled("No discovered hidden sites here; rumors and searches reveal leads.");
        }
        if (mapOverlayServices_) {
            ImGui::TextColored(tokens::Gold300, "Town service access");
            const auto* town = session.towns().town(state.currentTownId);
            if (town == nullptr) {
                ImGui::TextDisabled("Not in a town.");
            } else {
                std::set<std::string> shownTypes;
                for (const auto& building : town->buildings) {
                    if (building.serviceType == "residence") continue;
                    std::string reason;
                    const bool open = session.towns().serviceAvailable(state, *town,
                        building.id, reason);
                    ImGui::BulletText("%s — %s (%s)%s", building.name.c_str(),
                        building.serviceType.c_str(), open ? "open" : "unavailable",
                        open ? "" : (" — " + reason).c_str());
                    shownTypes.insert(building.serviceType);
                }
                if (const auto* tier = session.data().townTier(town->tierId)) {
                    ImGui::TextDisabled("Restock every %d day(s) | exchange %s | spirit-stone access %s",
                        std::max(1, tier->restockDays),
                        tier->exchange.enabled ? "enabled" : "unavailable",
                        tier->spiritStoneAccess.c_str());
                }
            }
        }
    }
    ImGui::EndChild();
}

void WorldScreen::drawScene(app::GameSession& session, app::AppScreen& screen) {
    if (scene_ == WorldScene::Realm || scene_ == WorldScene::Local)
        drawMapOverlays(session);
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float footer = session.state().activity.active
        ? ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2.0f + 4.0f
        : 0.0f;
    const float height = std::max(180.0f, available.y - footer);
    switch (scene_) {
    case WorldScene::Realm:
        realmMapPanel_.draw(session, available.x, height, assets_);
        break;
    case WorldScene::Local: {
        drawLocalHeader(session);
        const float localHeight = std::max(120.0f, height -
            ImGui::GetFrameHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y);
        if (session.state().inLocalArea) {
            std::string openNpcId;
            localAreaPanel_.draw(session, available.x, localHeight, assets_, openNpcId);
            if (!openNpcId.empty()) openActor(session, openNpcId);
            break;
        }
        if (!session.state().currentLocationId.empty()) {
            const bool exploring = !session.state().activeSiteId.empty();
            const float mapHeight = exploring ? std::max(260.0f, localHeight * 0.62f) : localHeight;
            std::string openNpcId;
            wildsMapPanel_.draw(session, available.x, mapHeight, assets_, openNpcId);
            if (!openNpcId.empty()) openActor(session, openNpcId);
            if (exploring) {
                ImGui::Separator();
                drawSiteExploration(session);
            }
            break;
        }
        drawTownTab(session, screen);
        break;
    }
    case WorldScene::Interior: {
        const auto* town = session.towns().town(session.state().currentTownId);
        if (town != nullptr)
            drawInteriorView(session, screen, *town, available.x, height);
        else
            ImGui::TextDisabled("The current town is not configured.");
        break;
    }
    case WorldScene::Transit:
        drawTransitScene(session);
        break;
    }
}

void WorldScreen::drawDock(app::GameSession& session) {
    ImGui::Separator();
    const auto openLedger = [this](int tab) {
        ledgerTab_ = tab;
        selectLedgerTab_ = true;
        ledgerOpen_ = true;
        routesOpen_ = false;
    };
    if (ImGui::Button("Civic")) openLedger(0);
    ImGui::SameLine();
    if (ImGui::Button("Journal")) openLedger(1);
    ImGui::SameLine();
    if (ImGui::Button("Organizations")) openLedger(2);
    ImGui::SameLine();
    if (ImGui::Button("Society")) openLedger(5);
    ImGui::SameLine();
    const std::string events = session.unreadWorldEvents() > 0
        ? "Events (" + std::to_string(session.unreadWorldEvents()) + ")"
        : "Events";
    if (ImGui::Button(events.c_str())) openLedger(3);
    ImGui::SameLine();
    if (ImGui::Button("Directory")) openLedger(4);
    ImGui::SameLine();
    const std::string lootLabel = session.state().pendingLoot.active
        ? "Loot (" + std::to_string(session.state().pendingLoot.entries.size()) + ")"
        : "Loot";
    if (ImGui::Button(lootLabel.c_str())) lootOpen_ = true;
    ImGui::SameLine();
    if (ImGui::Button("Routes##dock")) {
        routesOpen_ = true;
        ledgerOpen_ = false;
    }
}

void WorldScreen::drawLedger(app::GameSession& session) {
    if (!ledgerOpen_) return;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 560.0f,
        viewport->WorkPos.y + 80.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(540.0f, viewport->WorkSize.y - 120.0f),
        ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Ledger##world", &ledgerOpen_, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    const bool focus = selectLedgerTab_;
    if (ImGui::BeginTabBar("##ledger-tabs")) {
        if (ImGui::BeginTabItem("Civic", nullptr,
                focus && ledgerTab_ == 0 ? ImGuiTabItemFlags_SetSelected : 0)) {
            drawTownHallTab(session);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Journal", nullptr,
                focus && ledgerTab_ == 1 ? ImGuiTabItemFlags_SetSelected : 0)) {
            drawJournalTab(session);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Organizations", nullptr,
                focus && ledgerTab_ == 2 ? ImGuiTabItemFlags_SetSelected : 0)) {
            drawOrganizationsTab(session);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Events", nullptr,
                focus && ledgerTab_ == 3 ? ImGuiTabItemFlags_SetSelected : 0)) {
            drawEventsTab(session);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Directory", nullptr,
                focus && ledgerTab_ == 4 ? ImGuiTabItemFlags_SetSelected : 0)) {
            drawDirectory(session);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Society", nullptr,
                focus && ledgerTab_ == 5 ? ImGuiTabItemFlags_SetSelected : 0)) {
            drawSocietyTab(session);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    selectLedgerTab_ = false;
    ImGui::End();
}

void WorldScreen::drawDirectory(app::GameSession& session) {
    const auto& state = session.state();
    const auto* town = session.towns().town(state.currentTownId);
    if (town == nullptr) {
        ImGui::TextDisabled("No town is configured here.");
        return;
    }
    ImGui::TextColored(tokens::Gold500, "%s", town->name.c_str());
    ImGui::Separator();
    ImGui::Text("Buildings");
    for (const auto& building : town->buildings) {
        ImGui::PushID(building.id.c_str());
        if (ImGui::Selectable((building.name + "  [" + building.serviceType + "]").c_str(),
                selectedBuildingId_ == building.id)) {
            selectedBuildingId_ = building.id;
            switchScene(WorldScene::Local);
        }
        ImGui::PopID();
    }
    ImGui::Separator();
    ImGui::Text("People");
    for (const auto& npc : state.world.npcs) {
        if (!npc.alive) continue;
        if (npc.settlementId != state.currentTownId) continue;
        ImGui::PushID(npc.persistentId.c_str());
        if (ImGui::Selectable((npc.character.name + "  - " + npc.occupation).c_str()))
            openNpcConversation(session, npc.persistentId);
        ImGui::PopID();
    }
    for (const auto& bg : session.backgroundNpcs(state.currentTownId)) {
        ImGui::PushID(bg.id.c_str());
        if (ImGui::Selectable((bg.name + "  - " + bg.occupation).c_str()))
            openActor(session, bg.id);
        ImGui::PopID();
    }
}

void WorldScreen::drawRoutes(app::GameSession& session) {
    if (!routesOpen_) return;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 600.0f,
        viewport->WorkPos.y + 80.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(580.0f, viewport->WorkSize.y - 120.0f),
        ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Routes##world", &routesOpen_, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    drawTravelTab(session);
    ImGui::End();
}

void WorldScreen::drawLootModal(app::GameSession& session) {
    if (!lootOpen_) return;
    if (!session.state().pendingLoot.active) {
        lootOpen_ = false;
        return;
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
        viewport->WorkPos.y + viewport->WorkSize.y * 0.5f),
        ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(720.0f, 520.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Loot##world", &lootOpen_, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    drawLootPanel(session);
    ImGui::End();
}

void WorldScreen::drawTransitScene(app::GameSession& session) {
    beginPanel("world-transit-scene", "On the road", ImVec2(0.0f, 0.0f), true);
    const auto& state = session.state();
    const auto& transit = state.transit;
    std::string destination = transit.toId;
    if (const auto* town = session.towns().town(transit.toId)) destination = town->name;
    else if (const auto* location = session.data().location(transit.toId))
        destination = location->name;
    const float fraction = transit.totalMinutes > 0
        ? static_cast<float>(transit.traveledMinutes) /
            static_cast<float>(transit.totalMinutes) : 0.0f;
    ImGui::TextColored(tokens::Gold500, "Wilderness - heading to %s", destination.c_str());
    ImGui::ProgressBar(std::clamp(fraction, 0.0f, 1.0f), ImVec2(-1.0f, 0.0f),
        "journey progress");
    const int remaining = std::max(0, transit.totalMinutes - transit.traveledMinutes);
    ImGui::TextDisabled("%s left on foot", formatDuration(remaining / 60.0).c_str());
    ImGui::BeginDisabled(state.activity.active);
    if (ImGui::Button("Camp")) {
        core::Command command;
        command.type = core::CommandType::CampTransit;
        session.setStatus(session.execute(command).message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Forage")) {
        core::Command command;
        command.type = core::CommandType::ForageTransit;
        session.setStatus(session.execute(command).message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Turn back")) {
        core::Command command;
        command.type = core::CommandType::TurnBackTransit;
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Open atlas")) switchScene(WorldScene::Realm);
    ImGui::Separator();
    ImGui::TextDisabled("Camp, forage, turn back, and route details are also available in the Routes drawer.");
    endPanel();
}

void WorldScreen::drawHeader(app::GameSession& session, app::AppScreen& screen) {
    (void)screen;
    const auto& state = session.state();
    const auto& character = session.character();
    const auto* town = session.towns().town(state.currentTownId);
    const double clockHourValue = std::fmod(state.hoursIntoDay, 24.0);
    const int clockHour = static_cast<int>(std::floor(clockHourValue));
    const int clockMinute = static_cast<int>((clockHourValue - clockHour) * 60.0);
    if (town) {
        ImGui::TextColored(tokens::Gold500, "%s", town->name.c_str());
        ImGui::SameLine();
        const auto* tier = session.data().townTier(town->tierId);
        if (tier) ImGui::TextDisabled("| %s | spirit stones: %s",
            tier->name.c_str(), tier->spiritStoneAccess.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("| local hour %02d:00", session.towns().currentHour(state));
        if (const auto* here = session.playerLocation()) {
            ImGui::SameLine();
            ImGui::TextDisabled("| at %s", here->name.c_str());
        }
    }
    {
        static const char* seasonNames[] = {"Spring", "Summer", "Autumn", "Winter"};
        const long long dayOfYear = ((state.world.day % 360) + 360) % 360;
        const long long displayDay = state.world.day + 1;
        ImGui::TextDisabled("Day %lld %02d:%02d (%s) | Age %d | %d townsfolk",
            displayDay, clockHour, clockMinute, seasonNames[dayOfYear / 90],
            character.age, static_cast<int>(state.world.npcs.size()));
        const char* phaseName = clockHour < 5 ? "Night" : clockHour < 7 ? "Dawn"
            : clockHour < 17 ? "Day" : clockHour < 20 ? "Dusk" : "Night";
        const ImVec4 phaseColor = clockHour < 5 || clockHour >= 20 ? tokens::Gold700
            : clockHour < 7 || clockHour >= 17 ? tokens::Gold500 : tokens::Success;
        ImGui::TextColored(phaseColor, "%s", phaseName);
        ImGui::SameLine();
        ImGui::TextDisabled("| %s", clockHour >= 22 || clockHour < 6
            ? "most shops are shuttered"
            : clockHour < 20 ? "shops keep their hours" : "the streets thin out");
    }
    if (town) ImGui::TextWrapped("%s", town->description.c_str());
    {
        const auto pulseIt = state.townPulse.find(state.currentTownId);
        if (pulseIt != state.townPulse.end() && !pulseIt->second.weatherKind.empty() &&
            pulseIt->second.weatherKind != "clear") {
            const std::string& w = pulseIt->second.weatherKind;
            ImGui::Text("Weather: %s%s", w.c_str(),
                w == "rain" ? " — roads slow, fish bite" :
                w == "storm" ? " — roads slow badly, fish bite well" :
                w == "snow" ? " — herbs thin, beasts bold" : "");
        }
    }
    {
        const auto pulseIt = state.townPulse.find(state.currentTownId);
        if (pulseIt != state.townPulse.end() && !pulseIt->second.activeEventKind.empty() &&
            state.world.day <= pulseIt->second.eventExpiresDay) {
            const auto& pulse = pulseIt->second;
            const long long daysLeft = pulse.eventExpiresDay - state.world.day + 1;
            const bool harsh = pulse.activeEventKind == "merchant" ||
                pulse.activeEventKind == "festival";
            const ImVec4 color = harsh ? tokens::Success
                                       : tokens::Warning;
            ImGui::TextColored(color, "Town conditions: %s (severity %d, %lld day%s left) - %s",
                pulse.activeEventMessage.c_str(), pulse.eventSeverity, daysLeft,
                daysLeft == 1 ? "" : "s", townEventEffectSummary(pulse.activeEventKind));
        }
    }
    {
        const auto pulseIt = state.townPulse.find(state.currentTownId);
        if (pulseIt != state.townPulse.end() &&
            pulseIt->second.banditSuppressedUntilDay > 0 &&
            state.world.day <= pulseIt->second.banditSuppressedUntilDay)
            ImGui::TextDisabled("Roads are quiet: bandits lie low after recent defeats.");
        const auto watchIt = state.townPulse.find(state.currentTownId);
        if (watchIt != state.townPulse.end()) {
            const int shifts = watchIt->second.completedGuardShifts;
            ImGui::TextDisabled("Town watch: %s",
                shifts >= 5 ? "strong — roads feel safer" :
                shifts >= 2 ? "normal watch" : "thin watch");
        }
    }
    for (const auto& buff : character.activeBuffs) {
        if (state.masterMode)
            ImGui::TextDisabled("Effect: %s (%.1fh left)", buff.name.c_str(),
                buff.hoursRemaining);
        else
            ImGui::TextDisabled("Effect: %s", buff.name.c_str());
    }
    if (session.hasPendingBattle()) {
        ImGui::Separator();
        ImGui::TextColored(tokens::Warning, "A fight is upon you: %s",
            session.pendingBattle().opponentName.c_str());
        if (session.pendingBattleIsGroup()) {
            ImGui::TextDisabled("Group battle: %d foes | %s formation | %s / %s (x%.2f) | "
                "lead them yourself, then the warband closes in.",
                static_cast<int>(session.pendingBattle().groupEnemies.size()),
                session.pendingBattle().enemyFormation.c_str(),
                session.pendingBattle().terrain.c_str(),
                session.pendingBattle().weather.c_str(),
                session.pendingBattle().terrainModifier);
        }
        if (ImGui::Button("Fight yourself")) {
            session.beginPendingBattleDuel();
            screen = app::AppScreen::Sparring;
        }
        ImGui::SameLine();
        if (ImGui::Button("Auto-fight")) session.autoResolvePendingBattle();
        ImGui::SameLine();
        bool autoResolve = session.state().autoResolveFights;
        if (ImGui::Checkbox("Auto-resolve all fights", &autoResolve))
            session.state().autoResolveFights = autoResolve;
        ImGui::SameLine();
        ImGui::Checkbox("Verbose combat log", &session.state().verboseCombatLog);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Show detailed damage, defense, reaction, armor, momentum, and state calculations when fighting manually.");
        ImGui::Separator();
    }
    if (session.state().witnessPursuit.active) {
        ImGui::Separator();
        ImGui::TextColored(tokens::Cinnabar, "Witnesses are scattering (%d)!",
            static_cast<int>(session.state().witnessPursuit.fleeingNpcIds.size()));
        if (ImGui::Button("Pursue witnesses")) {
            std::string message;
            session.pursueWitnesses(message);
            session.setStatus(message);
        }
        ImGui::SameLine();
        if (ImGui::Button("Let them go")) {
            std::string message;
            session.abandonWitnesses(message);
            session.setStatus(message);
        }
        ImGui::Separator();
    }
    if (const auto pulseIt = session.state().townPulse.find(session.state().currentTownId);
        pulseIt != session.state().townPulse.end() && pulseIt->second.playerBounty > 0)
        ImGui::TextColored(tokens::Cinnabar,
            "Wanted here: a %d gold order for your capture.", pulseIt->second.playerBounty);
    if (!session.status().empty()) ImGui::TextWrapped("%s", session.status().c_str());
    drawActiveActivity(session);
    ImGui::Separator();
}

void WorldScreen::drawActiveActivity(app::GameSession& session) {
    auto& activity = session.state().activity;
    if (!activity.active) return;
    const float fraction = activity.workBased
        ? std::clamp(static_cast<float>(activity.completedWork /
            std::max(1.0, activity.requiredWork)), 0.0f, 1.0f)
        : std::clamp(static_cast<float>(activity.completedHours) /
            static_cast<float>(std::max(1, activity.totalHours)), 0.0f, 1.0f);
    if (activity.workBased) {
        ImGui::TextColored(tokens::Success,
            "Activity: %s  work %.1f / %.1f (%.0f%%)", activityLabel(session, activity).c_str(),
            activity.completedWork, activity.requiredWork, fraction * 100.0f);
    } else {
        ImGui::TextColored(tokens::Success,
            "Activity: %s  %d / %d h", activityLabel(session, activity).c_str(),
            activity.completedHours, activity.totalHours);
    }
    ImGui::SameLine();
    ImGui::ProgressBar(fraction, ImVec2(180.0f, 0.0f), "");
    if (activity.trainingCostPerHour > 0 && activity.trainingXpMultiplier > 1.0) {
        ImGui::SameLine();
        ImGui::TextDisabled("| training x%.2f XP, %d %s/h", activity.trainingXpMultiplier,
            activity.trainingCostPerHour,
            core::currencyName(activity.trainingCurrency));
    } else if (activity.trainingCostPerHour > 0) {
        ImGui::SameLine();
        ImGui::TextDisabled("| training fee %d %s/h", activity.trainingCostPerHour,
            core::currencyName(activity.trainingCurrency));
    }
    if (activity.contractShift) {
        ImGui::SameLine();
        ImGui::TextDisabled("| shift salary %d gold (prorated if you leave)",
            activity.contractSalary);
    }
    ImGui::SameLine();
    const int remaining = session.activities().remainingHours(session.character(), activity);
    ImGui::BeginDisabled(remaining <= 0);
    if (ImGui::Button("Advance 10m")) {
        core::Command command;
        command.type = core::CommandType::AdvanceActivity;
        command.amount = 1.0 / 6.0;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Advance 1 h")) {
        core::Command command;
        command.type = core::CommandType::AdvanceActivity;
        command.amount = 1.0;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Advance remaining")) {
        core::Command command;
        command.type = core::CommandType::AdvanceActivity;
        command.amount = static_cast<double>(remaining);
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::EndDisabled();
    disabledTooltip("The activity has no hours remaining.");
    ImGui::SameLine();
    if (ImGui::Button("Stop activity")) {
        core::Command command;
        command.type = core::CommandType::StopActivity;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
}

void WorldScreen::drawLootPanel(app::GameSession& session) {
    const auto& pile = session.state().pendingLoot;
    if (!pile.active) return;
    const auto& character = session.character();
    const auto& catalog = session.items().items();
    ImGui::Separator();
    ImGui::TextColored(tokens::Gold300, "Loot — from %s",
        pile.sourceName.empty() ? "the ground" : pile.sourceName.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("Take what you can carry; drop pack items here to make room. Leaving discards the rest.");
    ImGui::TextDisabled("Loot filter:");
    drawItemFilterBar(lootFilter_, catalog, "lootpile");
    ImGui::TextDisabled("Pack filter:");
    drawItemFilterBar(packFilter_, catalog, "lootpack");
    const float lootHeight = std::max(180.0f,
        std::min(420.0f, ImGui::GetContentRegionAvail().y - 90.0f));
    ImGui::BeginChild("loot-scroll", ImVec2(0.0f, lootHeight), ImGuiChildFlags_Borders,
        ImGuiWindowFlags_AlwaysVerticalScrollbar);
    if (ImGui::BeginTable("loot-table", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Loot pile");
        ImGui::TableSetupColumn("Your pack");
        ImGui::TableHeadersRow();
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const std::vector<core::LootEntry> entries = pile.entries;
        if (entries.empty()) ImGui::TextDisabled("Nothing left to take.");
        for (const auto& entry : entries) {
            if (!entry.isCurrency) {
                const auto defIt = catalog.find(entry.itemId);
                if (defIt != catalog.end() &&
                    !itemMatchesFilter(lootFilter_, defIt->second,
                        session.itemPowerInfo(entry.itemId) ?
                            session.itemPowerInfo(entry.itemId)->powerBand : std::string{}))
                    continue;
            }
            ImGui::PushID(entry.entryId.c_str());
            std::string label;
            if (entry.isCurrency) {
                label = core::formatCurrency({entry.quantity, entry.currency});
            } else {
                const auto found = catalog.find(entry.itemId);
                label = (found == catalog.end() ? entry.itemId : found->second.name) +
                    " x" + std::to_string(entry.quantity);
                if (found != catalog.end())
                    label += " (" + std::to_string(found->second.weight * entry.quantity) + " wt)";
            }
            {
                const auto defIt2 = catalog.find(entry.itemId);
                const auto rc = defIt2 == catalog.end()
                    ? RarityColors{0.88f, 0.86f, 0.80f}
                    : rarityColor(defIt2->second.rarity.c_str());
                if (assets_ != nullptr) {
                    const std::string iconName = entry.isCurrency
                        ? std::string{"icon_coin_pouch"}
                        : visuals::itemIconName(entry.itemId,
                            defIt2 == catalog.end() ? std::string{}
                                                    : defIt2->second.category);
                    if (const ImTextureID icon = assets_->texture(iconName.c_str());
                        icon != 0) {
                        ImGui::Image(icon, ImVec2(20.0f, 20.0f));
                        ImGui::SameLine();
                    }
                }
                ImGui::TextColored(ImVec4(rc.r, rc.g, rc.b, 1.0f), "%s", label.c_str());
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Take all")) {
                core::Command command;
                command.type = core::CommandType::TakeLoot;
                command.targetId = entry.entryId;
                command.amount = -1.0;
                session.setStatus(session.execute(command).message);
            }
            if (entry.quantity > 1) {
                ImGui::SameLine();
                int& takeAmount = lootTakeAmounts_[entry.entryId];
                amountInput(("take-amount-" + entry.entryId).c_str(), takeAmount,
                    entry.quantity, false);
                ImGui::SameLine();
                if (ImGui::SmallButton("Take")) {
                    core::Command command;
                    command.type = core::CommandType::TakeLoot;
                    command.targetId = entry.entryId;
                    command.amount = static_cast<double>(takeAmount);
                    session.setStatus(session.execute(command).message);
                }
            }
            ImGui::PopID();
        }
        ImGui::TableNextColumn();
        ImGui::Text("Pack weight %.1f / %.1f", character.inventory.carriedWeight,
            character.inventory.maximumWeight);
        const std::vector<core::InventoryStack> stacks = character.inventory.stacks;
        for (const auto& stack : stacks) {
            const auto found = catalog.find(stack.itemId);
            if (found != catalog.end() &&
                !itemMatchesFilter(packFilter_, found->second,
                    session.itemPowerInfo(stack.itemId) ?
                        session.itemPowerInfo(stack.itemId)->powerBand : std::string{}))
                continue;
            const std::string identifier = stack.instanceId.empty() ? stack.itemId : stack.instanceId;
            ImGui::PushID(("pack" + identifier).c_str());
            if (assets_ != nullptr && found != catalog.end()) {
                const std::string iconName =
                    visuals::itemIconName(stack.itemId, found->second.category);
                if (const ImTextureID icon = assets_->texture(iconName.c_str());
                    icon != 0) {
                    ImGui::Image(icon, ImVec2(20.0f, 20.0f));
                    ImGui::SameLine();
                }
            }
            ImGui::Text("%s x%d", found == catalog.end() ? stack.itemId.c_str()
                : found->second.name.c_str(), stack.quantity);
            ImGui::SameLine();
            int dropAmount = 1;
            if (stack.instanceId.empty()) {
                int& stored = lootDropAmounts_[identifier];
                if (stack.quantity > 1) {
                    amountInput(("drop-amount-" + identifier).c_str(), stored,
                        stack.quantity, false);
                    ImGui::SameLine();
                }
                dropAmount = std::clamp(stored, 1, std::max(1, stack.quantity));
            }
            if (ImGui::SmallButton("Drop")) {
                core::Command command;
                command.type = core::CommandType::MoveToLoot;
                command.targetId = identifier;
                command.amount = static_cast<double>(dropAmount);
                session.setStatus(session.execute(command).message);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    if (ImGui::Button("Take all loot")) {
        core::Command command;
        command.type = core::CommandType::TakeAllLoot;
        session.setStatus(session.execute(command).message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Leave the rest")) {
        core::Command command;
        command.type = core::CommandType::LeaveLoot;
        session.setStatus(session.execute(command).message);
    }
    ImGui::Separator();
}

void WorldScreen::drawTownTab(app::GameSession& session, app::AppScreen& screen) {
    const auto& state = session.state();
    const auto* town = session.towns().town(state.currentTownId);
    if (!town) {
        ImGui::TextDisabled("The current town is not configured.");
        return;
    }
    if (selectedTownId_ != town->id) {
        selectedTownId_ = town->id;
        selectedBuildingId_.clear();
        selectedArenaStyleId_.clear();
    }
    if (selectedBuildingId_.empty() || !findTownBuilding(*town, selectedBuildingId_))
        selectedBuildingId_ = town->buildings.empty() ? "" : town->buildings.front().id;

    ImGui::TextColored(tokens::Gold500, "Today in %s", town->name.c_str());
    for (const auto& line : session.townDigest(town->id, 4))
        ImGui::BulletText("%s", line.c_str());
    ImGui::Separator();

    const auto& townSpace = session.townSpace();
    if (!townSpace.currentBuildingId.empty()) {
        const ImVec2 availableInterior = ImGui::GetContentRegionAvail();
        drawInteriorView(session, screen, *town, availableInterior.x,
            std::max(200.0f, availableInterior.y - 8.0f));
        return;
    }
    if (ImGui::Button("Map view")) townMapView_ = true;
    ImGui::SameLine();
    if (ImGui::Button("List view")) townMapView_ = false;

    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float trailing = ImGui::GetFrameHeightWithSpacing() +
        ImGui::GetTextLineHeightWithSpacing() +
        (session.state().activity.active
            ? ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2.0f + 4.0f
            : 0.0f) + 10.0f;
    const float height = std::max(140.0f, available.y - trailing);
    const float listWidth = std::max(190.0f, available.x * 0.24f);
    const float detailWidth = std::max(320.0f, available.x * 0.46f);

    (void)detailWidth;
    if (townMapView_) {
        drawTownMap(session, *town, available.x, height);
        return;
    }
    if (ImGui::BeginTable("##town-columns", 3,
            ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, listWidth);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.5f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        drawBuildingList(session, *town, 0.0f, height);
        ImGui::TableNextColumn();
        drawBuildingDetail(session, screen, *town, 0.0f, height);
        ImGui::TableNextColumn();
        drawPeoplePanel(session, *town, height);
        ImGui::EndTable();
    }
}

void WorldScreen::openNpcConversation(app::GameSession& session,
                                      const std::string& npcId) {
    const auto* npc = session.findNpc(npcId);
    if (npc == nullptr || !npc->alive) return;
    selectedNpcId_ = npcId;
    selectedActorId_ = npcId;
    npcDetailOpen_ = true;
    backgroundDetailOpen_ = false;
    beastDetailOpen_ = false;
    confirmAttack_ = false;
    if (conversationNpcId_ != npcId) {
        conversationNpcId_ = npcId;
        conversationLog_.clear();
    }
}

void WorldScreen::openActor(app::GameSession& session, const std::string& actorId) {
    if (actorId.rfind("bg:", 0) == 0) {
        if (!session.findBackgroundNpc(actorId).has_value()) return;
        selectedActorId_ = actorId;
        backgroundDetailOpen_ = true;
        beastDetailOpen_ = false;
        npcDetailOpen_ = false;
        bgConfirmAttack_ = false;
        bgTopicIndex_ = 0;
        return;
    }
    if (actorId.rfind("beast:", 0) == 0) {
        if (!session.findWildBeast(actorId).has_value()) return;
        selectedActorId_ = actorId;
        beastDetailOpen_ = true;
        backgroundDetailOpen_ = false;
        npcDetailOpen_ = false;
        beastConfirmAttack_ = false;
        return;
    }
    openNpcConversation(session, actorId);
}

void WorldScreen::drawTownMap(app::GameSession& session, const registry::TownDefinition& town,
                              float width, float height) {
    std::string openNpcId;
    townMapPanel_.draw(session, town, width, height, selectedBuildingId_, openNpcId,
                       assets_);
    if (!openNpcId.empty()) openActor(session, openNpcId);
}

void WorldScreen::drawInteriorView(app::GameSession& session, app::AppScreen& screen,
                                   const registry::TownDefinition& town,
                                   float width, float height) {
    const auto* building = session.currentBuilding();
    beginPanel("world-town-interior", building ? building->name.c_str() : "Interior",
        ImVec2(width, height), true);
    if (!building) {
        ImGui::TextDisabled("You are not inside a building.");
        endPanel();
        return;
    }
    const auto& state = session.state();
    const auto& space = session.townSpace();
    const auto* interior = session.currentInterior();
    const auto* room = session.currentRoom();
    const int hour = session.towns().currentHour(state);

    const auto send = [&session](core::CommandType type, const std::string& target,
                                 const std::string& method) {
        core::Command command;
        command.type = type;
        command.targetId = target;
        command.customName = method;
        session.setStatus(session.execute(command).message);
    };

    ImGui::TextDisabled("%s | alarm level %d | %s", building->serviceType.c_str(),
        space.alarmLevel, space.trespass ? "TRESPASS" : "welcome");
    if (space.trespass)
        ImGui::TextColored(tokens::Warning, "You do not belong here. Awareness: %s (suspicion %d)",
            space.awareness.c_str(), space.suspicion);
    if (space.hidden) ImGui::TextColored(tokens::Success, "Hidden in the shadows.");

    drawBuildingServices(session, screen, town, *building);

    {
        ImGui::Separator();
        sectionHeading("People here");
        bool any = false;
        for (const auto& npc : state.world.npcs) {
            if (!npc.alive || npc.settlementId != town.id ||
                npc.currentLocationId != building->id) continue;
            any = true;
            ImGui::PushID(npc.persistentId.c_str());
            ImGui::Text("%s", npc.character.name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("- %s | %s", npc.occupation.c_str(),
                session.npcPresence(npc).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Speak"))
                openNpcConversation(session, npc.persistentId);
            ImGui::PopID();
        }
        for (const auto& bg : session.backgroundNpcs(town.id)) {
            if (systems::PopulaceEngine::locationAt(bg, hour, town) != building->id)
                continue;
            any = true;
            ImGui::PushID(bg.id.c_str());
            ImGui::Text("%s", bg.name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("- %s", bg.occupation.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Speak")) openActor(session, bg.id);
            ImGui::PopID();
        }
        if (!any) ImGui::TextDisabled("No one else is inside right now.");
    }

    if (!interior) {
        ImGui::TextDisabled("This building has no interior configured.");
        if (ImGui::Button("Leave building")) send(core::CommandType::LeaveBuilding, "", "");
        endPanel();
        return;
    }

    // Isometric room grid with the same cursor-anchored zoom / drag pan model
    // as the town and realm maps.
    int maxX = 1;
    int maxY = 1;
    for (const auto& roomDef : interior->rooms) {
        maxX = std::max(maxX, roomDef.gridX + roomDef.width);
        maxY = std::max(maxY, roomDef.gridY + roomDef.height);
    }
    const std::string interiorViewId = building->id + "|" + interior->id;
    if (interiorViewBuildingId_ != interiorViewId) {
        interiorViewBuildingId_ = interiorViewId;
        interiorFitPending_ = true;
        interiorZoom_ = 1.0f;
        interiorPan_ = {0.0f, 0.0f};
    }
    const ImVec2 interiorAvailable = ImGui::GetContentRegionAvail();
    const float interiorWidth = std::max(280.0f, interiorAvailable.x);
    const float interiorHeight = std::clamp(interiorAvailable.y * 0.48f,
        190.0f * uiScale(), 340.0f * uiScale());
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const ImVec2 canvasSize(interiorWidth, interiorHeight);
    ImGui::InvisibleButton("##interior-grid", canvasSize,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
            ImGuiButtonFlags_MouseButtonMiddle);
    const bool gridHovered = ImGui::IsItemHovered();
    const bool gridClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(canvasPos,
        ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
        IM_COL32(16, 18, 20, 255), 6.0f);

    TownProjection projection;
    projection.mode = TownViewMode::Isometric;
    projection.tileWidth = 54.0f;
    projection.tileHeight = 27.0f;
    float minX = 1.0e9f, maxScreenX = -1.0e9f;
    float minY = 1.0e9f, maxScreenY = -1.0e9f;
    for (int gy = 0; gy <= maxY; ++gy) {
        for (int gx = 0; gx <= maxX; ++gx) {
            const TownPoint vertex = projection.gridVertexWorld(gx, gy);
            minX = std::min(minX, vertex.x);
            maxScreenX = std::max(maxScreenX, vertex.x);
            minY = std::min(minY, vertex.y);
            maxScreenY = std::max(maxScreenY, vertex.y);
        }
    }
    const float worldWidth = std::max(1.0f, maxScreenX - minX);
    const float worldHeight = std::max(1.0f, maxScreenY - minY);
    if (interiorFitPending_) {
        interiorZoom_ = std::clamp(std::min(
            (canvasSize.x - 28.0f) / worldWidth,
            (canvasSize.y - 28.0f) / worldHeight), 0.35f, 1.8f);
        interiorPan_.x = (canvasSize.x - worldWidth * interiorZoom_) * 0.5f -
            minX * interiorZoom_;
        interiorPan_.y = (canvasSize.y - worldHeight * interiorZoom_) * 0.5f -
            minY * interiorZoom_;
        interiorFitPending_ = false;
    }
    if (gridHovered && ImGui::GetIO().MouseWheel != 0.0f) {
        projection.origin = {canvasPos.x, canvasPos.y};
        projection.pan = interiorPan_;
        projection.zoom = interiorZoom_;
        const TownPoint before = projection.screenToWorld({mouse.x, mouse.y});
        interiorZoom_ = std::clamp(interiorZoom_ *
            std::pow(1.15f, ImGui::GetIO().MouseWheel), 0.35f, 2.6f);
        interiorPan_.x = (mouse.x - canvasPos.x) - before.x * interiorZoom_;
        interiorPan_.y = (mouse.y - canvasPos.y) - before.y * interiorZoom_;
    }
    if (gridHovered && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle) ||
            ImGui::IsMouseDragging(ImGuiMouseButton_Right))) {
        interiorPan_.x += ImGui::GetIO().MouseDelta.x;
        interiorPan_.y += ImGui::GetIO().MouseDelta.y;
    }
    projection.origin = {canvasPos.x, canvasPos.y};
    projection.pan = interiorPan_;
    projection.zoom = interiorZoom_;

    int hoverCellX = -1;
    int hoverCellY = -1;
    if (gridHovered)
        projection.screenToCell({mouse.x, mouse.y}, hoverCellX, hoverCellY);
    const registry::InteriorRoomDefinition* hoveredRoom = nullptr;
    // Draw floors back-to-front (row order) so isometric platforms overlap
    // naturally; each room is an extruded diamond slab.
    for (int row = 0; row < maxY; ++row) {
        for (const auto& roomDef : interior->rooms) {
            if (roomDef.gridY != row) continue;
            const TownPoint top = projection.worldToScreen(
                projection.gridVertexWorld(roomDef.gridX, roomDef.gridY));
            const TownPoint right = projection.worldToScreen(
                projection.gridVertexWorld(roomDef.gridX + roomDef.width, roomDef.gridY));
            const TownPoint bottom = projection.worldToScreen(
                projection.gridVertexWorld(roomDef.gridX + roomDef.width,
                    roomDef.gridY + roomDef.height));
            const TownPoint left = projection.worldToScreen(
                projection.gridVertexWorld(roomDef.gridX, roomDef.gridY + roomDef.height));
            const ImVec2 topI(top.x, top.y), rightI(right.x, right.y);
            const ImVec2 bottomI(bottom.x, bottom.y), leftI(left.x, left.y);
            const bool current = roomDef.id == space.currentRoomId;
            const bool hoveredRoomCell = hoverCellX >= roomDef.gridX &&
                hoverCellX < roomDef.gridX + roomDef.width &&
                hoverCellY >= roomDef.gridY &&
                hoverCellY < roomDef.gridY + roomDef.height;
            if (hoveredRoomCell) hoveredRoom = &roomDef;
            const float wall = 9.0f * interiorZoom_;
            const ImU32 floorColor = current
                ? ImGui::GetColorU32(ImVec4(0.42f, 0.33f, 0.16f, 1.0f))
                : hoveredRoomCell
                    ? ImGui::GetColorU32(ImVec4(0.29f, 0.29f, 0.31f, 1.0f))
                    : ImGui::GetColorU32(ImVec4(0.22f, 0.22f, 0.24f, 1.0f));
            const ImU32 sideColor = current
                ? IM_COL32(84, 62, 28, 255) : IM_COL32(42, 43, 48, 255);
            const ImU32 borderColor = current
                ? ImGui::GetColorU32(tokens::Gold500)
                : ImGui::GetColorU32(ImVec4(0.12f, 0.12f, 0.13f, 1.0f));
            // Visible front-facing side walls of the platform.
            draw->AddQuadFilled(
                ImVec2(rightI.x, rightI.y + wall), ImVec2(bottomI.x, bottomI.y + wall),
                bottomI, rightI, sideColor);
            draw->AddQuadFilled(
                ImVec2(bottomI.x, bottomI.y + wall), ImVec2(leftI.x, leftI.y + wall),
                leftI, bottomI, IM_COL32(34, 35, 40, 255));
            // Floor diamond.
            draw->AddQuadFilled(topI, rightI, bottomI, leftI, floorColor);
            draw->AddQuad(topI, rightI, bottomI, leftI, borderColor, 1.6f);
            // Low back-wall highlights.
            const TownPoint center = projection.worldToScreen(projection.gridVertexWorld(
                static_cast<float>(roomDef.gridX) + static_cast<float>(roomDef.width) * 0.5f,
                static_cast<float>(roomDef.gridY) + static_cast<float>(roomDef.height) * 0.5f));
            draw->AddText(ImVec2(center.x - 18.0f, center.y - 7.0f),
                ImGui::GetColorU32(ImVec4(0.90f, 0.88f, 0.82f, 1.0f)),
                roomDef.name.c_str());
        }
    }
    if (gridClicked && hoveredRoom && hoveredRoom->id != space.currentRoomId)
        send(core::CommandType::MoveToRoom, hoveredRoom->id, "");
    if (gridHovered && hoveredRoom)
        ImGui::SetTooltip("%s - click to move here", hoveredRoom->name.c_str());
    else if (gridHovered && !interior->rooms.empty())
        ImGui::SetTooltip("Isometric interior: wheel zooms, right/middle-drag pans.");
    ImGui::TextDisabled("Isometric interior | wheel: zoom | right/middle-drag: pan | click a room to move");
    ImGui::SameLine();
    if (ImGui::SmallButton("Fit##interior-fit")) interiorFitPending_ = true;

    ImGui::Separator();
    if (room) {
        ImGui::TextColored(tokens::Gold500, "%s", room->name.c_str());
        if (!room->containers.empty()) {
            sectionHeading("Containers");
            for (const auto& container : room->containers) {
                const std::string key = building->id + ":" + container.id;
                int lockLevel = container.lockLevel;
                bool looted = false;
                if (const auto found = space.containers.find(key); found != space.containers.end()) {
                    lockLevel = found->second.lockLevel;
                    looted = found->second.looted;
                }
                ImGui::Text("%s%s", container.name.c_str(),
                    looted ? " (emptied)" : lockLevel > 0 ? " (locked)" : "");
                if (looted) continue;
                if (lockLevel <= 0) {
                    if (ImGui::SmallButton(("Search##" + container.id).c_str()))
                        send(core::CommandType::PickContainer, container.id, "");
                } else {
                    ImGui::TextDisabled("Lock level %d", lockLevel);
                    if (ImGui::SmallButton(("Force##" + container.id).c_str()))
                        send(core::CommandType::PickContainer, container.id, "force");
                    ImGui::SameLine();
                    if (ImGui::SmallButton(("Blast##" + container.id).c_str()))
                        send(core::CommandType::PickContainer, container.id, "blast");
                    ImGui::SameLine();
                    if (ImGui::SmallButton(("Silent##" + container.id).c_str()))
                        send(core::CommandType::PickContainer, container.id, "silent");
                }
            }
        }
    }

    sectionHeading("Doors");
    for (const auto& door : building->doors) {
        const std::string key = building->id + ":" + door.id;
        bool open = door.access == "public" && hour >= door.openHour &&
            hour < door.closeHour;
        if (const auto found = space.doors.find(key); found != space.doors.end())
            open = open || found->second.open || found->second.broken;
        ImGui::Text("%s door (%s): %s", door.id.c_str(), door.access.c_str(),
            open ? "open" : "closed");
        if (open || door.lockLevel <= 0) continue;
        ImGui::SameLine();
        if (ImGui::SmallButton(("Key##" + door.id).c_str()))
            send(core::CommandType::OpenDoor, door.id, "key");
        ImGui::SameLine();
        if (ImGui::SmallButton(("Force##" + door.id).c_str()))
            send(core::CommandType::OpenDoor, door.id, "force");
        ImGui::SameLine();
        if (ImGui::SmallButton(("Blast##" + door.id).c_str()))
            send(core::CommandType::OpenDoor, door.id, "blast");
        ImGui::SameLine();
        if (ImGui::SmallButton(("Silent##" + door.id).c_str()))
            send(core::CommandType::OpenDoor, door.id, "silent");
    }

    ImGui::Separator();
    if (ImGui::Button(space.hidden ? "Step out of hiding" : "Hide"))
        send(core::CommandType::HideInRoom, "", "");
    ImGui::SameLine();
    if (ImGui::Button("Leave building"))
        send(core::CommandType::LeaveBuilding, "", "");
    if (space.awareness == "confronted" || space.awareness == "hostile") {
        ImGui::SameLine();
        if (ImGui::Button("Surrender to guards"))
            send(core::CommandType::SurrenderToGuards, "", "");
    }
    endPanel();
}

void WorldScreen::drawTavernMealAndLodging(app::GameSession& session,
                                           const registry::TownDefinition& town,
                                           const registry::TownBuildingDefinition& building,
                                           bool serviceOpen) {
    ImGui::TextDisabled("Meal: %.0f %s, hunger -%.0f | Lodging: %.0f %s / %d h",
        building.mealPrice, core::currencyName(building.mealCurrency),
        building.mealHungerReduction, building.lodgingPrice,
        core::currencyName(building.lodgingCurrency), building.lodgingHours);
    ImGui::BeginDisabled(!serviceOpen);
    if (ImGui::Button(("Buy meal##" + building.id).c_str())) {
        core::Command command;
        command.type = core::CommandType::TavernMeal;
        command.locationId = town.id;
        command.buildingId = building.id;
        session.setStatus(session.execute(command).message);
    }
    ImGui::SameLine();
    if (ImGui::Button(("Rent room##" + building.id).c_str())) {
        core::Command command;
        command.type = core::CommandType::TavernLodge;
        command.locationId = town.id;
        command.buildingId = building.id;
        command.amount = building.lodgingHours;
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();
    disabledTooltip("This service is unavailable right now.");
}

void WorldScreen::drawTavernLife(app::GameSession& session,
                                 const registry::TownDefinition& town,
                                 const registry::TownBuildingDefinition& building) {
    auto& state = session.state();
    auto& pulse = state.townPulse[town.id];
    sectionHeading("Rumor board");
    if (pulse.rumorBoardDay != state.world.day || pulse.rumorBoard.empty()) {
        ImGui::TextDisabled("The board is being rewritten for the day.");
    }
    const bool listened = pulse.rumorListens > 0;
    const bool bought = pulse.rumorRoundsBought > 0;
    if (bought) {
        for (const auto& card : pulse.rumorBoard)
            ImGui::BulletText("%s", card.text.c_str());
    } else if (listened && !pulse.rumorBoard.empty()) {
        ImGui::TextWrapped("%s", pulse.rumorBoard.front().text.c_str());
    } else {
        ImGui::TextDisabled("Listen to the room or buy a round to hear what is moving.");
    }
    ImGui::BeginDisabled(listened);
    if (ImGui::Button(("Listen for free##" + building.id).c_str())) {
        core::Command command;
        command.type = core::CommandType::ListenRumors;
        command.locationId = town.id;
        command.buildingId = building.id;
        command.amount = 0.0;
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(bought);
    if (ImGui::Button(("Buy a round (5 gold)##" + building.id).c_str())) {
        core::Command command;
        command.type = core::CommandType::ListenRumors;
        command.locationId = town.id;
        command.buildingId = building.id;
        command.amount = 1.0;
        session.setStatus(session.execute(command).message);
    }
    ImGui::EndDisabled();

    sectionHeading("Table and games");
    bool any = false;
    for (const auto& npc : state.world.npcs) {
        if (!npc.alive || npc.lifeStage == "child" ||
            npc.settlementId != town.id) continue;
        any = true;
        ImGui::PushID(npc.persistentId.c_str());
        ImGui::Text("%s", npc.character.name.c_str());
        ImGui::SameLine();
        ImGui::BeginDisabled(npc.lastMealDay == state.world.day);
        if (ImGui::SmallButton("Share a meal")) {
            core::Command command;
            command.type = core::CommandType::ShareMeal;
            command.targetId = npc.persistentId;
            command.locationId = town.id;
            command.buildingId = building.id;
            session.setStatus(session.execute(command).message);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::SmallButton("Dice (5g)")) {
            core::Command command;
            command.type = core::CommandType::TavernGame;
            command.targetId = npc.persistentId;
            command.customName = "dice";
            command.amount = 5.0;
            session.setStatus(session.execute(command).message);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Arm-wrestle (5g)")) {
            core::Command command;
            command.type = core::CommandType::TavernGame;
            command.targetId = npc.persistentId;
            command.customName = "arm";
            command.amount = 5.0;
            session.setStatus(session.execute(command).message);
        }
        ImGui::PopID();
    }
    if (!any) ImGui::TextDisabled("No one here is free for a meal or a game today.");

    sectionHeading("Town crier");
    const auto digest = session.townDigest(town.id, 3);
    for (const auto& line : digest)
        ImGui::BulletText("%s", line.c_str());
}

void WorldScreen::drawBuildingServices(app::GameSession& session, app::AppScreen& screen,
                                       const registry::TownDefinition& town,
                                       const registry::TownBuildingDefinition& building) {
    std::string serviceAvailability;
    const bool serviceOpen = session.towns().serviceAvailable(session.state(), town,
        building.id, serviceAvailability);
    const auto* definition = findBuildingDefinition(session.data(), building.buildingId);
    const core::Npc* keeper = findNpc(session.state(), building.npcId);

    sectionHeading("Services");
    if (definition != nullptr && !definition->description.empty())
        ImGui::TextWrapped("%s", definition->description.c_str());
    ImGui::TextDisabled("Type: %s | %s", building.serviceType.c_str(),
        serviceOpen ? "open" : "unavailable");
    if (!serviceOpen && !serviceAvailability.empty())
        ImGui::TextColored(tokens::Warning, "%s", serviceAvailability.c_str());
    if (keeper != nullptr) {
        const bool working = keeper->currentLocationId == keeper->workplaceId;
        ImGui::Text("Keeper: %s - %s", keeper->character.name.c_str(),
            working ? "working" : "away");
        if (!keeper->dialogue.empty())
            ImGui::TextDisabled("\"%s\"", keeper->dialogue.c_str());
    }

    if (building.serviceType == "tavern") {
        if (ImGui::CollapsingHeader("Meal and lodging", ImGuiTreeNodeFlags_DefaultOpen))
            drawTavernMealAndLodging(session, town, building, serviceOpen);
        if (ImGui::CollapsingHeader("Pantry and provisions", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!serviceOpen)
                ImGui::TextColored(tokens::Warning, "%s", serviceAvailability.c_str());
            if (ImGui::CollapsingHeader("Buy", ImGuiTreeNodeFlags_DefaultOpen))
                drawShopServices(session, town, building, serviceOpen, 1);
            if (ImGui::CollapsingHeader("Sell", ImGuiTreeNodeFlags_DefaultOpen))
                drawShopServices(session, town, building, serviceOpen, 2);
        }
        if (ImGui::CollapsingHeader("Tavern life"))
            drawTavernLife(session, town, building);
    } else if (building.serviceType == "training_arena") {
        if (ImGui::CollapsingHeader("Training hall", ImGuiTreeNodeFlags_DefaultOpen))
            drawTrainingArena(session, screen, town, building, keeper, serviceOpen);
    } else if (building.serviceType == "exchange") {
        if (ImGui::CollapsingHeader("Exchange", ImGuiTreeNodeFlags_DefaultOpen))
            drawExchange(session, town, building, serviceOpen);
    } else if (building.serviceType == "farm") {
        sectionHeading("Farm");
        const core::FarmState* farm = session.farmForTarget(building.id);
        int ready = 0;
        int growing = 0;
        int empty = 0;
        if (farm != nullptr) {
            for (const auto& cell : farm->cells) {
                if (cell.stage == core::FarmStage::Ready) ++ready;
                else if (cell.cropItemId.empty()) ++empty;
                else ++growing;
            }
        }
        ImGui::Text("%d ready | %d growing | %d empty", ready, growing, empty);
        if (ImGui::Button(("Open farm##" + building.id).c_str()))
            farmPanel_.open(building.id);
    } else if (building.serviceType == "town_hall") {
        if (ImGui::CollapsingHeader("Civic office"))
            ImGui::TextWrapped("Records, contracts, and the property registry live in the "
                "Civic ledger. Jobs are taken at the building or location that offers them.");
    } else if (building.serviceType == "clinic" ||
               building.serviceType == "healing_clinic") {
        if (ImGui::CollapsingHeader("Treatment", ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto clinics = session.currentTownClinics();
        if (clinics.empty()) {
            ImGui::TextDisabled("No clinic serves this town.");
        } else {
            for (const auto& clinicInfo : clinics) {
                if (!clinicInfo.open) {
                    ImGui::TextDisabled("%s — %s (unavailable: %s)", clinicInfo.name.c_str(),
                        clinicInfo.doctorName.c_str(),
                        clinicInfo.reason.empty() ? "no doctor on duty" :
                            clinicInfo.reason.c_str());
                    continue;
                }
                ImGui::Text("%s — %s | handles nodes at %.0f%%+ | fee %dg",
                    clinicInfo.name.c_str(), clinicInfo.doctorName.c_str(),
                    clinicInfo.minNodeIntegrity * 100.0, clinicInfo.fee);
                ImGui::SameLine();
                if (ImGui::SmallButton(("Enter##" + clinicInfo.buildingId).c_str())) {
                    core::Command command;
                    command.type = core::CommandType::EnterBuilding;
                    command.targetId = clinicInfo.buildingId;
                    session.setStatus(session.execute(command).message);
                }
            }
            ImGui::TextWrapped("Open the Character Sheet Anatomy tab for treatment. A doctor "
                "can treat an injury only when the worst affected node is at or above their "
                "threshold; treatment takes the recovery time off the clock.");
        }
        }
    } else if (isTradeBuilding(building) || !building.stockItemIds.empty()) {
        sectionHeading("Trade");
        if (!serviceOpen)
            ImGui::TextColored(tokens::Warning, "%s", serviceAvailability.c_str());
        if (ImGui::CollapsingHeader("Buy", ImGuiTreeNodeFlags_DefaultOpen))
            drawShopServices(session, town, building, serviceOpen, 1);
        if (ImGui::CollapsingHeader("Sell", ImGuiTreeNodeFlags_DefaultOpen))
            drawShopServices(session, town, building, serviceOpen, 2);
        if (building.serviceType == "market" || building.serviceType == "spirit_market") {
            if (ImGui::CollapsingHeader("Market ledger, caravans & trade board"))
                drawMarketPanel(session, town, building, serviceOpen);
        }
    } else {
        ImGui::TextDisabled("No public trade counter here.");
    }

    const auto activityIds = session.towns().activityIdsForBuilding(town, building.id);
    if (!activityIds.empty()) {
        if (ImGui::CollapsingHeader("Activities and work")) {
            ImGui::TextDisabled("Practice and jobs offered by this building.");
            for (const auto& activityId : activityIds) {
                drawActivityOffer(session, activityId, building.id,
                    building.npcId, serviceOpen,
                    serviceOpen ? "" : serviceAvailability, false);
            }
        }
    }
    ImGui::Separator();
}

void WorldScreen::drawPropertyView(app::GameSession& session) {
    const std::string propertyId = session.presentPropertyId();
    auto& state = session.state();
    const auto ownedIt = state.ownedProperties.find(propertyId);
    const auto* property = session.data().property(propertyId);
    if (ownedIt == state.ownedProperties.end() || !property) return;
    auto& owned = ownedIt->second;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f - 340.0f,
        viewport->WorkPos.y + 70.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(680.0f, viewport->WorkSize.y - 140.0f),
        ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(("Home — " + property->name + "##property-view").c_str(),
            &propertyViewOpen_, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    ImGui::TextColored(tokens::Gold500, "%s", property->name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %s%s | day %lld",
        owned.rented ? "rented" : "owned",
        property->landSize.empty() ? "" : (" | " + property->landSize + " land").c_str(),
        static_cast<long long>(state.world.day));
    if (owned.rented)
        ImGui::TextDisabled("Rented until day %lld.", owned.rentExpiryDay);
    if (ImGui::Button("Leave property##home-view")) {
        core::Command leave;
        leave.type = core::CommandType::LeaveProperty;
        session.setStatus(session.execute(leave).message);
        propertyViewOpen_ = false;
        ImGui::End();
        return;
    }
    ImGui::Separator();

    ImGui::PushID(propertyId.c_str());
    if (ImGui::BeginTabBar("##home-tabs")) {
    if (ImGui::BeginTabItem("Home")) {
        {
            int storedUnits = 0;
            if (const auto stock = state.propertyStorage.find(propertyId);
                stock != state.propertyStorage.end())
                for (const auto& entry : stock->second) storedUnits += entry.quantity;
            const int capacity = session.propertyStorageCapacity(propertyId);
            ImGui::TextDisabled("Storage: %d%s | maids %d | stewards %d | restock budget %d gold/day",
                storedUnits, capacity > 0
                    ? (" / " + std::to_string(capacity)).c_str() : " (unlimited)",
                owned.maids, owned.stewards, owned.restockBudget);
            if (owned.facilityIncomeLifetime > 0 || owned.lastFacilityIncome > 0)
                ImGui::TextDisabled("Business ledger: last payout %d on day %lld | lifetime %d",
                    owned.lastFacilityIncome, owned.lastFacilityIncomeDay,
                    owned.facilityIncomeLifetime);
        }
        if (ImGui::CollapsingHeader("Site and facilities", ImGuiTreeNodeFlags_DefaultOpen)) {
            for (const auto& built : owned.facilities) {
                const auto* facility = session.data().facility(built.facilityId);
                std::string status = state.world.day >= built.readyDay ? "ready"
                    : "under construction — " +
                        std::to_string(built.readyDay - state.world.day) + " day(s) left";
                if (built.pendingGrade > built.grade && built.upgradeReadyDay > state.world.day)
                    status += " | expanding to grade " + std::to_string(built.pendingGrade) +
                        " — " + std::to_string(built.upgradeReadyDay - state.world.day) +
                        " day(s) left";
                ImGui::TextDisabled("Facility: %s%s | %s",
                    facility ? facility->name.c_str() : built.facilityId.c_str(),
                    facility && facility->maxGrade > 1
                        ? (" | grade " + std::to_string(built.grade) + "/" +
                           std::to_string(facility->maxGrade)).c_str() : "",
                    status.c_str());
            }
            for (const auto& facility : session.data().facilities()) {
                const bool landHouseFacility = property->kind == "land" &&
                    facility.requiredKind == "house" &&
                    owned.hasReadyFacility("residence", state.world.day);
                if (facility.requiredKind != "any" && facility.requiredKind != property->kind &&
                    !landHouseFacility)
                    continue;
                if (owned.hasFacility(facility.id)) {
                    const int grade = owned.facilityGrade(facility.id);
                    if (facility.maxGrade > 1 && grade < facility.maxGrade) {
                        bool builtReady = false;
                        const core::OwnedFacilityState* builtEntry = nullptr;
                        for (const auto& entry : owned.facilities)
                            if (entry.facilityId == facility.id) {
                                builtEntry = &entry;
                                if (state.world.day >= entry.readyDay) builtReady = true;
                            }
                        const bool pendingUpgrade = builtEntry != nullptr &&
                            builtEntry->pendingGrade > builtEntry->grade &&
                            builtEntry->upgradeReadyDay > state.world.day;
                        if (pendingUpgrade) {
                            ImGui::TextDisabled("%s expanding to grade %d — %lld day(s) left",
                                facility.name.c_str(), builtEntry->pendingGrade,
                                builtEntry->upgradeReadyDay - state.world.day);
                            continue;
                        }
                        ImGui::BeginDisabled(!builtReady);
                        const int price = std::max(facility.upgradePrice,
                            facility.upgradePrice * grade);
                        if (ImGui::SmallButton(("Upgrade " + facility.name + " to grade " +
                                std::to_string(grade + 1) + " (" + std::to_string(price) +
                                " " + core::currencyName(facility.upgradeCurrency) +
                                ")##" + facility.id).c_str())) {
                            core::Command command;
                            command.type = core::CommandType::UpgradeFacility;
                            command.targetId = facility.id;
                            command.actorId = propertyId;
                            session.setStatus(session.execute(command).message);
                        }
                        ImGui::EndDisabled();
                        disabledTooltip("Finish construction before upgrading.");
                    }
                    continue;
                }
                ImGui::PushID(facility.id.c_str());
                if (actionButton(("Build " + facility.name).c_str(),
                        ActionVariant::Secondary, ImVec2(0.0f, 0.0f))) {
                    core::Command command;
                    command.type = core::CommandType::BuildFacility;
                    command.targetId = facility.id;
                    command.actorId = propertyId;
                    session.setStatus(session.execute(command).message);
                }
                ImGui::PopID();
                ImGui::SameLine();
                ImGui::TextDisabled("%d %s, %d day(s)", facility.price,
                    core::currencyName(facility.currency), facility.buildDays);
            }
            for (const auto& built : owned.facilities) {
                if (state.world.day < built.readyDay) continue;
                const auto* facility = session.data().facility(built.facilityId);
                if (facility == nullptr) continue;
                if (facility->id != "forge_workshop" && facility->id != "alchemy_lab" &&
                    facility->id != "guest_rooms") continue;
                double ambient = 0.0;
                if (const auto* propTown = session.towns().town(property->townId))
                    ambient = std::max(0.0, propTown->ambientQi);
                const double estimate = std::ceil(facility->price * 0.02 *
                    (1.0 + ambient) * (owned.stewards > 0 ? 1.25 : 1.0));
                ImGui::TextDisabled("  %s income: about %d %s/day%s",
                    facility->name.c_str(), static_cast<int>(estimate),
                    core::currencyName(facility->currency),
                    owned.stewards > 0 ? " (steward +25%)" : "");
            }
        }

        sectionHeader("Household");
        if (ImGui::SmallButton("Sleep at home (8h)")) {
            core::Command command;
            command.type = core::CommandType::BeginActivity;
            command.activityKind = core::ActivityKind::Sleep;
            command.buildingId = propertyId;
            command.locationId = property->townId;
            command.amount = 8.0;
            session.setStatus(session.execute(command).message);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Family dinner (2h)")) {
            core::Command command;
            command.type = core::CommandType::FamilyDinner;
            command.targetId = propertyId;
            session.setStatus(session.execute(command).message);
        }
        if (property->garden) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Tend garden")) {
                core::Command command;
                command.type = core::CommandType::TendGarden;
                command.targetId = propertyId;
                session.setStatus(session.execute(command).message);
            }
        }

        if (ImGui::CollapsingHeader("Kitchen", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!owned.hasReadyFacility("kitchen", state.world.day)) {
                ImGui::TextDisabled("A ready kitchen is required.");
            } else {
                std::vector<std::string> ingredients;
                for (const auto& stack : session.character().inventory.stacks)
                    if (stack.quantity > 0 && session.rawFoodProfile(stack.itemId).organic &&
                        std::find(ingredients.begin(), ingredients.end(), stack.itemId) ==
                            ingredients.end())
                        ingredients.push_back(stack.itemId);
                if (const auto st = state.propertyStorage.find(propertyId);
                    st != state.propertyStorage.end())
                    for (const auto& stack : st->second)
                        if (stack.quantity > 0 && session.rawFoodProfile(stack.itemId).organic &&
                            std::find(ingredients.begin(), ingredients.end(), stack.itemId) ==
                                ingredients.end())
                            ingredients.push_back(stack.itemId);
                std::sort(ingredients.begin(), ingredients.end());
                if (ingredients.empty())
                    ImGui::TextDisabled("Store or carry an organic ingredient to cook.");
                for (const auto& itemId : ingredients) {
                    const auto it = session.items().items().find(itemId);
                    if (it == session.items().items().end()) continue;
                    ImGui::PushID(("meal-" + itemId).c_str());
                    if (ImGui::SmallButton(("Cook & eat " + it->second.name).c_str())) {
                        core::Command meal;
                        meal.type = core::CommandType::HomeMeal;
                        meal.actorId = propertyId;
                        meal.targetId = itemId;
                        session.setStatus(session.execute(meal).message);
                    }
                    ImGui::PopID();
                }
            }
        }

        if (ImGui::CollapsingHeader("Training Room", ImGuiTreeNodeFlags_DefaultOpen)) {
            const int grade = owned.readyFacilityGrade("training_room", state.world.day);
            if (grade <= 0) {
                ImGui::TextDisabled("No ready Training Room. Build one here; open-ground practice is in Character Sheet > Training.");
            } else {
                const auto info = session.trainingFacilityInfo("physical_training",
                    propertyId, property->townId);
                ImGui::TextDisabled("Training Room grade %d | XP x%.2f | %d %s/hour",
                    grade, info.xpMultiplier, info.costPerHour,
                    core::currencyName(info.currency));
                const bool homeTrainingReachable = state.currentLocationId.empty();
                ImGui::BeginDisabled(!homeTrainingReachable);
                const auto startHomeTraining = [&session, &propertyId, &property](double hours) {
                    core::Command command;
                    command.type = core::CommandType::BeginActivity;
                    command.activityKind = core::ActivityKind::Activity;
                    command.targetId = "physical_training";
                    command.buildingId = propertyId;
                    command.locationId = property->townId;
                    command.amount = hours;
                    session.setStatus(session.execute(command).message);
                };
                if (ImGui::SmallButton("Train body (1 h)"))
                    startHomeTraining(1.0);
                ImGui::SameLine();
                if (ImGui::SmallButton("Train body (4 h)"))
                    startHomeTraining(4.0);
                ImGui::EndDisabled();
                disabledTooltip("Return to town to train at home.");
                ImGui::TextDisabled("Technique training: Character Sheet > Training, choose this property as the Training place.");
            }
        }

        if (ImGui::CollapsingHeader("Farm and pond")) {
            if (owned.hasReadyFacility("farm_plot", state.world.day)) {
                core::FarmState* plot = session.farmForTarget(propertyId);
                if (plot != nullptr) {
                    int ready = 0;
                    int growing = 0;
                    int empty = 0;
                    for (const auto& cell : plot->cells) {
                        if (cell.stage == core::FarmStage::Ready) ++ready;
                        else if (cell.cropItemId.empty()) ++empty;
                        else ++growing;
                    }
                    ImGui::Text("Farm plot ready — %d x %d beds | %d ready | %d growing | %d empty",
                        plot->width, plot->height, ready, growing, empty);
                    ImGui::TextDisabled("Plow, plant, water, fertilize, tend, and harvest each bed. "
                        "Harvests store directly at the property (overflow goes to loot).");
                    if (ImGui::Button(("Open farm##" + propertyId).c_str()))
                        farmPanel_.open(propertyId);
                } else {
                    ImGui::TextDisabled("No ready farm plot. Build one on land.");
                }
            } else {
                ImGui::TextDisabled("No ready farm plot. Build one on land.");
            }
            if (owned.hasReadyFacility("pond", state.world.day)) {
                const long long left = std::max(0LL, owned.pondNextYieldDay - state.world.day);
                ImGui::Text("Pond ready — next fish in %lld day(s); fish are stored at the property.",
                    left);
                ImGui::TextDisabled("Irrigation: all farm beds gain +15 moisture each day before growth.");
            } else {
                ImGui::TextDisabled("No ready pond. Build one on land.");
            }
        }

        if (ImGui::CollapsingHeader("Household staff")) {
            ImGui::Text("Maids %d (2 gold/day) | Stewards %d (5 gold/day) | Restock budget %d gold/day",
                owned.maids, owned.stewards, owned.restockBudget);
            const bool hasHome = property->kind == "house" ||
                owned.hasReadyFacility("residence", state.world.day);
            if (!hasHome) {
                ImGui::TextDisabled("Build a residence before hiring staff.");
            } else {
                if (ImGui::SmallButton("Hire maid (30 gold)")) {
                    core::Command hire;
                    hire.type = core::CommandType::HireHouseStaff;
                    hire.actorId = propertyId;
                    hire.targetId = "maid";
                    session.setStatus(session.execute(hire).message);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Hire steward (60 gold)")) {
                    core::Command hire;
                    hire.type = core::CommandType::HireHouseStaff;
                    hire.actorId = propertyId;
                    hire.targetId = "steward";
                    session.setStatus(session.execute(hire).message);
                }
            }
            if (ImGui::SmallButton("Budget +10")) {
                core::Command budget;
                budget.type = core::CommandType::SetHouseBudget;
                budget.actorId = propertyId;
                budget.amount = owned.restockBudget + 10;
                session.setStatus(session.execute(budget).message);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Budget +50")) {
                core::Command budget;
                budget.type = core::CommandType::SetHouseBudget;
                budget.actorId = propertyId;
                budget.amount = owned.restockBudget + 50;
                session.setStatus(session.execute(budget).message);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Clear budget")) {
                core::Command budget;
                budget.type = core::CommandType::SetHouseBudget;
                budget.actorId = propertyId;
                budget.amount = 0;
                session.setStatus(session.execute(budget).message);
            }
            if (!owned.lastRestockReceipt.empty())
                ImGui::TextDisabled("Last restock: %s", owned.lastRestockReceipt.c_str());
            ImGui::TextDisabled("A maid removes manual cooking time. A steward buys food from town stock into property storage, runs facility trade (+25% income), and can auto-supply a stall.");
        }

        if (ImGui::CollapsingHeader("Qi array")) {
            if (owned.arrayTier <= 0) {
                ImGui::TextDisabled("No Qi array installed.");
            } else {
                ImGui::Text("Tier %d | %s | charge %.0f", owned.arrayTier,
                    !owned.arrayEnabled ? "switched off"
                        : owned.arrayChargeUnits > 0.0 ? "active"
                        : "dormant (store accepted spirit stones here)",
                    owned.arrayChargeUnits);
            }
            const auto* town = session.towns().town(property->townId);
            const auto* tier = town ? session.data().townTier(town->tierId) : nullptr;
            const int cap = tier == nullptr ? 0
                : tier->spiritStoneAccess == "abundant" ? 3
                : tier->spiritStoneAccess == "scarce" ? 1 : 0;
            if (owned.arrayTier < cap) {
                const int next = owned.arrayTier + 1;
                const int cost = next == 1 ? 200 : next == 2 ? 1000 : 5000;
                if (ImGui::SmallButton(("Install / upgrade to tier " + std::to_string(next) +
                        " (" + std::to_string(cost) + " gold)").c_str())) {
                    core::Command upgrade;
                    upgrade.type = core::CommandType::UpgradeQiArray;
                    upgrade.actorId = propertyId;
                    session.setStatus(session.execute(upgrade).message);
                }
            } else if (cap > 0) {
                ImGui::TextDisabled("Town Array Master cap: tier %d.", cap);
            }
            if (owned.arrayTier > 0) {
                ImGui::SameLine();
                if (ImGui::SmallButton(owned.arrayEnabled ? "Switch off" : "Switch on")) {
                    core::Command toggle;
                    toggle.type = core::CommandType::ToggleQiArray;
                    toggle.actorId = propertyId;
                    session.setStatus(session.execute(toggle).message);
                }
            }
            if (const auto stock = state.propertyStorage.find(propertyId);
                stock != state.propertyStorage.end()) {
                for (const char* stoneId : {"spirit_stone_low", "spirit_stone_mid",
                        "spirit_stone_high", "spirit_stone_supreme"}) {
                    int count = 0;
                    for (const auto& stack : stock->second)
                        if (stack.itemId == stoneId) count += stack.quantity;
                    if (count > 0) ImGui::BulletText("%s x%d in property stock", stoneId, count);
                }
            }
            ImGui::TextDisabled("Store spirit stones via Storage. Tier 1 accepts Low+, tier 2 Mid+, tier 3 High+.");
        }

        if (owned.hasReadyFacility("animal_pen", state.world.day)) {
            if (ImGui::CollapsingHeader("Animal pen", ImGuiTreeNodeFlags_DefaultOpen)) {
                int usedUnits = 0;
                std::string cullTarget;
                if (ImGui::BeginTable("##pen-animals", 4,
                        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Animal");
                    ImGui::TableSetupColumn("Growth");
                    ImGui::TableSetupColumn("Fed");
                    ImGui::TableSetupColumn("##action", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                    ImGui::TableHeadersRow();
                    std::set<std::string> listed;
                    for (const auto& penAnimal : owned.animals) {
                        if (!listed.insert(penAnimal.speciesId).second) continue;
                        const auto* def = session.data().animal(penAnimal.speciesId);
                        usedUnits += def != nullptr ? def->capacityCost : 1;
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(def != nullptr
                            ? def->name.c_str() : penAnimal.speciesId.c_str());
                        ImGui::TableNextColumn();
                        ImGui::Text("%d%%", def != nullptr && def->growDays > 0
                            ? std::min(100, penAnimal.growthDays * 100 / def->growDays)
                            : 100);
                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", penAnimal.fedThroughDay >= state.world.day
                            ? "fed" : "hungry");
                        ImGui::TableNextColumn();
                        ImGui::PushID(penAnimal.speciesId.c_str());
                        if (ImGui::SmallButton("Cull"))
                            cullTarget = penAnimal.speciesId;
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
                if (!cullTarget.empty()) {
                    core::Command command;
                    command.type = core::CommandType::CullAnimal;
                    command.targetId = cullTarget;
                    command.actorId = propertyId;
                    session.setStatus(session.execute(command).message);
                }
                ImGui::TextDisabled("Pen capacity: %d / 20", usedUnits);
                if (actionButton("Tend pen", ActionVariant::Secondary)) {
                    core::Command command;
                    command.type = core::CommandType::TendPen;
                    command.targetId = propertyId;
                    session.setStatus(session.execute(command).message);
                }
                for (const char* speciesId : {"chicken", "goat", "pig", "ox"}) {
                    const auto* def = session.data().animal(speciesId);
                    if (!def) continue;
                    ImGui::SameLine();
                    ImGui::PushID(speciesId);
                    if (ImGui::SmallButton(("Buy " + def->name).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::BuyLivestock;
                        command.targetId = speciesId;
                        command.actorId = propertyId;
                        session.setStatus(session.execute(command).message);
                    }
                    ImGui::PopID();
                }
            }
        }
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Storage")) {
        const auto& character = session.character();
        const int capacity = session.propertyStorageCapacity(propertyId);
        int used = 0;
        if (const auto storedCount = state.propertyStorage.find(propertyId);
            storedCount != state.propertyStorage.end())
            for (const auto& stack : storedCount->second) used += stack.quantity;
        ImGui::TextDisabled("Storeroom %d%s | Transfer quantity:",
            used, capacity > 0 ? (" / " + std::to_string(capacity)).c_str() : " (unlimited)");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        storageAmount_ = std::clamp(storageAmount_, 1, 999);
        ImGui::InputInt("##storage-transfer-qty", &storageAmount_);
        ImGui::SameLine();
        ImGui::TextDisabled("Use All to move an entire stack.");
        const float storageHeight = std::max(160.0f,
            ImGui::GetContentRegionAvail().y - 8.0f);
        struct StorageAction {
            bool deposit{true};
            std::string itemId;
            std::string instanceId;
            int amount{1};
        };
        std::vector<StorageAction> actions;
        if (ImGui::BeginTable("##storage-columns", 2, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            sectionHeader("Pack");
            if (ImGui::BeginTable("##pack-storage", 3,
                    ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                        ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
                    ImVec2(0.0f, storageHeight))) {
                ImGui::TableSetupColumn("Item");
                ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthFixed, 44.0f);
                ImGui::TableSetupColumn("##action", ImGuiTableColumnFlags_WidthFixed, 104.0f);
                ImGui::TableHeadersRow();
                for (std::size_t row = 0; row < character.inventory.stacks.size(); ++row) {
                    const auto& stack = character.inventory.stacks[row];
                    const auto found = session.items().items().find(stack.itemId);
                    ImGui::PushID(static_cast<int>(row));
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(found == session.items().items().end()
                        ? stack.itemId.c_str() : found->second.name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", stack.quantity);
                    ImGui::TableNextColumn();
                    if (ImGui::SmallButton("Store"))
                        actions.push_back({true, stack.itemId, stack.instanceId, storageAmount_});
                    ImGui::SameLine();
                    if (ImGui::SmallButton("All"))
                        actions.push_back({true, stack.itemId, stack.instanceId, 9999});
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::TableNextColumn();
            sectionHeader("Storeroom");
            const auto storedIt = state.propertyStorage.find(propertyId);
            if (storedIt == state.propertyStorage.end() || storedIt->second.empty()) {
                emptyState("Nothing is stored here yet.");
            } else if (ImGui::BeginTable("##stored-items", 3,
                    ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                        ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
                    ImVec2(0.0f, storageHeight))) {
                ImGui::TableSetupColumn("Item");
                ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthFixed, 44.0f);
                ImGui::TableSetupColumn("##action", ImGuiTableColumnFlags_WidthFixed, 104.0f);
                ImGui::TableHeadersRow();
                for (std::size_t row = 0; row < storedIt->second.size(); ++row) {
                    const auto& stack = storedIt->second[row];
                    const auto found = session.items().items().find(stack.itemId);
                    ImGui::PushID(static_cast<int>(row));
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(found == session.items().items().end()
                        ? stack.itemId.c_str() : found->second.name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", stack.quantity);
                    ImGui::TableNextColumn();
                    if (ImGui::SmallButton("Take"))
                        actions.push_back({false, stack.itemId, stack.instanceId, storageAmount_});
                    ImGui::SameLine();
                    if (ImGui::SmallButton("All"))
                        actions.push_back({false, stack.itemId, stack.instanceId, 9999});
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::EndTable();
        }
        for (const auto& action : actions) {
            core::Command command;
            command.type = action.deposit
                ? core::CommandType::DepositItem : core::CommandType::WithdrawItem;
            command.targetId = action.itemId;
            command.actorId = propertyId;
            command.amount = static_cast<double>(action.amount);
            if (!action.instanceId.empty()) command.customName = action.instanceId;
            session.setStatus(session.execute(command).message);
        }
        ImGui::EndTabItem();
    }
        ImGui::EndTabBar();
    }
    ImGui::PopID();
    ImGui::End();
}


void WorldScreen::drawTownHallTab(app::GameSession& session) {
    beginPanel("world-town-hall-panel", nullptr, ImVec2(0.0f, 0.0f), true);
    const auto& state = session.state();
    const auto* town = session.towns().town(state.currentTownId);
    if (!town) {
        ImGui::TextDisabled("No town hall is available here.");
        endPanel();
        return;
    }
    const auto* tier = session.data().townTier(town->tierId);
    ImGui::TextColored(tokens::Gold500, "%s - Town Hall", town->name.c_str());
    if (tier) {
        ImGui::TextDisabled("%s | population %d | spirit stones: %s", tier->name.c_str(),
            town->population, tier->spiritStoneAccess.c_str());
    }
    const auto pulseIt = state.townPulse.find(town->id);
    const core::TownPulseState* pulse =
        pulseIt == state.townPulse.end() ? nullptr : &pulseIt->second;
    if (pulse && !pulse->activeEventKind.empty() &&
        state.world.day <= pulse->eventExpiresDay) {
        ImGui::TextColored(tokens::Warning, "%s",
            pulse->activeEventMessage.c_str());
        ImGui::TextDisabled("This lasts until day %lld.", pulse->eventExpiresDay);
        ImGui::Separator();
    }
    ImGui::Text("Civic office");
    ImGui::TextWrapped("Work is found where it happens: farms, forges, libraries, "
        "arenas, and the forests and mines around town. The hall keeps records, "
        "registers property and organizations, and posts the contract board.");
    sectionHeading("Who is hiring");
    {
        bool anyHiring = false;
        for (const auto& building : town->buildings) {
            const auto hiring = session.towns().activityIdsForBuilding(*town, building.id);
            for (const auto& activityId : hiring) {
                const auto* activity = findActivity(session.data(), activityId);
                if (activity == nullptr || !activity->isJob()) continue;
                anyHiring = true;
                ImGui::BulletText("%s at %s (%s)", activity->name.c_str(),
                    building.name.c_str(),
                    activity->jobType == "contract" ? "contract" : "daily");
            }
        }
        if (!anyHiring) ImGui::TextDisabled("No paid work is posted in town today.");
    }
    sectionHeading("Bounty board");
    if (pulse) {
        const int banditAmount = session.bountyAmount(town->id, "bandit");
        ImGui::Text("Bandits: %d unclaimed at %d gold each%s",
            pulse->pendingBanditBounties, banditAmount,
            banditAmount <= 0 ? " (suspended while roads are quiet)" : "");
        ImGui::BeginDisabled(pulse->pendingBanditBounties <= 0 || banditAmount <= 0);
        if (ImGui::Button("Claim bandit bounty")) {
            core::Command command;
            command.type = core::CommandType::ClaimBounty;
            command.targetId = "bandit";
            session.setStatus(session.execute(command).message);
        }
        ImGui::EndDisabled();
        disabledTooltip("No bandit bounty is available.");
        const int beastAmount = session.bountyAmount(town->id, "beast");
        ImGui::Text("Beasts: %d unclaimed at %d gold each",
            pulse->pendingBeastBounties, beastAmount);
        ImGui::BeginDisabled(pulse->pendingBeastBounties <= 0 || beastAmount <= 0);
        if (ImGui::Button("Claim beast bounty")) {
            core::Command command;
            command.type = core::CommandType::ClaimBounty;
            command.targetId = "beast";
            session.setStatus(session.execute(command).message);
        }
        ImGui::EndDisabled();
        disabledTooltip("No beast bounty is available.");
    }
    if (pulse && pulse->playerBounty > 0) {
        ImGui::Separator();
        sectionHeading("Order for your capture");
        ImGui::TextColored(tokens::Cinnabar,
            "A %d gold order is posted for you here (until day %lld).",
            pulse->playerBounty, pulse->bountyUntilDay);
        if (ImGui::Button("Pay the order")) {
            std::string message;
            session.payBounty(message);
            session.setStatus(message);
        }
    }
    ImGui::Separator();
    sectionHeading("Your market stall");
    {
        auto& shop = session.state().shop;
        if (!shop.open || shop.townId != town->id) {
            if (ImGui::Button("Open a stall here (10 gold)")) {
                core::Command command;
                command.type = core::CommandType::OpenShop;
                session.setStatus(session.execute(command).message);
            }
            if (shop.open)
                ImGui::TextDisabled("Your stall is open in %s.", shop.townId.c_str());
        } else {
            ImGui::TextDisabled("Open at %s. Lifetime sales: %d gold.",
                shop.buildingId.c_str(), shop.goldEarned);
            std::vector<std::string> itemIds;
            for (const auto& stack : session.character().inventory.stacks) {
                if (stack.quantity <= 0 || stack.itemId == core::GoldCoinItemId) continue;
                if (std::find(itemIds.begin(), itemIds.end(), stack.itemId) == itemIds.end())
                    itemIds.push_back(stack.itemId);
            }
            static int stockIndex = 0;
            static int stockAmount = 1;
            if (!itemIds.empty()) {
                stockIndex = std::clamp(stockIndex, 0,
                    static_cast<int>(itemIds.size()) - 1);
                std::vector<std::string> nameStorage;
                for (const auto& id : itemIds) {
                    const auto it = session.items().items().find(id);
                    nameStorage.push_back(it == session.items().items().end()
                        ? id : it->second.name);
                }
                std::vector<const char*> names;
                for (const auto& name : nameStorage) names.push_back(name.c_str());
                ImGui::SetNextItemWidth(220.0f);
                ImGui::Combo("##stall-item", &stockIndex, names.data(),
                    static_cast<int>(names.size()));
                ImGui::SameLine();
                ImGui::SetNextItemWidth(70.0f);
                ImGui::InputInt("##stall-qty", &stockAmount);
                ImGui::SameLine();
                if (ImGui::Button("Stock")) {
                    core::Command command;
                    command.type = core::CommandType::StockShop;
                    command.targetId = itemIds[static_cast<std::size_t>(stockIndex)];
                    command.amount = static_cast<double>(stockAmount);
                    session.setStatus(session.execute(command).message);
                }
                ImGui::SameLine();
                if (ImGui::Button("Take back")) {
                    core::Command command;
                    command.type = core::CommandType::StockShop;
                    command.targetId = itemIds[static_cast<std::size_t>(stockIndex)];
                    command.amount = -static_cast<double>(std::abs(stockAmount));
                    session.setStatus(session.execute(command).message);
                }
            } else {
                ImGui::TextDisabled("You have nothing in your pack to stock.");
            }
            for (auto& [itemId, quantity] : shop.stock) {
                if (quantity <= 0) continue;
                const auto it = session.items().items().find(itemId);
                ImGui::Text("%s x%d", it == session.items().items().end()
                    ? itemId.c_str() : it->second.name.c_str(), quantity);
                ImGui::SameLine();
                int price = shop.prices.contains(itemId) ? shop.prices[itemId]
                    : (it == session.items().items().end() ? 1 : it->second.value);
                ImGui::SetNextItemWidth(90.0f);
                if (ImGui::InputInt(("price##" + itemId).c_str(), &price)) {
                    core::Command command;
                    command.type = core::CommandType::SetShopPrice;
                    command.targetId = itemId;
                    command.amount = static_cast<double>(price);
                    session.execute(command);
                }
            }
            if (ImGui::CollapsingHeader("Stall supply chain (steward automation)")) {
                std::vector<std::string> supplierIds{"", };
                std::vector<std::string> supplierNames{"None"};
                for (const auto& [propertyId, owned] : state.ownedProperties) {
                    (void)owned;
                    const auto* property = session.data().property(propertyId);
                    if (property == nullptr || property->townId != town->id) continue;
                    supplierIds.push_back(propertyId);
                    supplierNames.push_back(property->name);
                }
                int supplierIndex = 0;
                for (std::size_t i = 0; i < supplierIds.size(); ++i)
                    if (supplierIds[i] == shop.supplyPropertyId) supplierIndex = static_cast<int>(i);
                std::vector<const char*> supplierLabels;
                for (const auto& name : supplierNames) supplierLabels.push_back(name.c_str());
                ImGui::SetNextItemWidth(230.0f);
                if (ImGui::Combo("Supply property##stall-supply", &supplierIndex,
                        supplierLabels.data(), static_cast<int>(supplierLabels.size()))) {
                    core::Command command;
                    command.type = core::CommandType::SetStallSupply;
                    command.targetId = supplierIds[static_cast<std::size_t>(supplierIndex)];
                    command.amount = static_cast<double>(
                        std::max(1, shop.autoSupplyTarget));
                    command.customName = shop.autoSupplyEnabled ? "on" : "off";
                    if (command.targetId.empty()) command.customName = "off";
                    session.setStatus(session.execute(command).message);
                }
                int target = shop.autoSupplyTarget;
                ImGui::SetNextItemWidth(100.0f);
                if (ImGui::InputInt("Target per item##stall-supply-target", &target)) {
                    target = std::clamp(target, 1, 50);
                    if (!shop.supplyPropertyId.empty()) {
                        core::Command command;
                        command.type = core::CommandType::SetStallSupply;
                        command.targetId = shop.supplyPropertyId;
                        command.amount = static_cast<double>(target);
                        command.customName = shop.autoSupplyEnabled ? "on" : "off";
                        session.setStatus(session.execute(command).message);
                    }
                }
                if (!shop.supplyPropertyId.empty()) {
                    const auto ownedIt = state.ownedProperties.find(shop.supplyPropertyId);
                    const int stewards = ownedIt == state.ownedProperties.end()
                        ? 0 : ownedIt->second.stewards;
                    ImGui::SameLine();
                    if (ImGui::Button(shop.autoSupplyEnabled
                            ? "Pause auto-supply##stall-supply-toggle"
                            : "Enable auto-supply##stall-supply-toggle")) {
                        core::Command command;
                        command.type = core::CommandType::SetStallSupply;
                        command.targetId = shop.supplyPropertyId;
                        command.amount = static_cast<double>(
                            std::max(1, shop.autoSupplyTarget));
                        command.customName = shop.autoSupplyEnabled ? "off" : "on";
                        session.setStatus(session.execute(command).message);
                    }
                    if (shop.autoSupplyEnabled)
                        ImGui::TextDisabled("Steward-run: up to %d per item/day | steward(s) %d | moved last restock: %d",
                            shop.autoSupplyTarget, stewards, shop.autoSuppliedLast);
                    else
                        ImGui::TextDisabled("Auto-supply is paused. A steward at the supplier is required.");
                } else {
                    ImGui::TextDisabled("Pick an owned property in this town with a hired steward.");
                }
            }
        }
    }
    ImGui::Separator();
    ImGui::Text("Town notices");
    {
        const long long dayOfYear = ((state.world.day % 360) + 360) % 360;
        const long long daysToMarket = (7 - (state.world.day % 7)) % 7;
        ImGui::TextDisabled("Weekly market day in %lld day(s).", daysToMarket);
        struct FestivalWindow { const char* townId; long long start; long long end; const char* name; };
        static const FestivalWindow windows[] = {
            {"green_river_town", 270, 278, "Harvest Festival"},
            {"cloudstep_market", 40, 47, "Lantern Festival"},
            {"azure_cloud_city", 180, 187, "Founding Day"}};
        for (const auto& window : windows) {
            if (window.townId != town->id) continue;
            if (dayOfYear < window.start)
                ImGui::TextDisabled("%s begins in %lld day(s).", window.name,
                    window.start - dayOfYear);
            else if (dayOfYear <= window.end)
                ImGui::TextColored(tokens::Success, "%s is on!", window.name);
        }
        if (pulse && pulse->activeEventKind == "festival" &&
            state.world.day <= pulse->eventExpiresDay) {
            if (ImGui::Button("Join the festival contest (5 gold)")) {
                core::Command command;
                command.type = core::CommandType::JoinFestival;
                session.setStatus(session.execute(command).message);
            }
            ImGui::SameLine();
            if (ImGui::Button("Riddle booth (3 gold)")) {
                core::Command command;
                command.type = core::CommandType::FestivalStall;
                command.customName = "riddle";
                session.setStatus(session.execute(command).message);
            }
            ImGui::SameLine();
            if (ImGui::Button("Strength game (3 gold)")) {
                core::Command command;
                command.type = core::CommandType::FestivalStall;
                command.customName = "strength";
                session.setStatus(session.execute(command).message);
            }
            ImGui::SameLine();
            if (ImGui::Button("Dice table (3 gold)")) {
                core::Command command;
                command.type = core::CommandType::FestivalStall;
                command.customName = "dice";
                session.setStatus(session.execute(command).message);
            }
        }
    }
    ImGui::Separator();
    ImGui::Text("Your registrations");
    {
        const auto& character = session.character();
        if (character.society.memberships.empty())
            ImGui::TextDisabled("No organization memberships recorded.");
        for (const auto& membership : character.society.memberships)
            ImGui::Text("%s — %s (contribution %.0f)", membership.organizationId.c_str(),
                membership.rankId.c_str(), membership.contribution);
    }
    ImGui::Separator();
    ImGui::Text("Property registry");
    for (const auto& property : session.data().properties()) {
        if (property.townId != town->id) continue;
        const bool owned = state.ownedProperties.contains(property.id);
        ImGui::Text("%s (%s) — buy %d %s", property.name.c_str(), property.kind.c_str(),
            property.price, core::currencyName(property.currency));
        if (property.rentPrice > 0)
            ImGui::TextDisabled("rent %d %s / %d days | bed x%.1f%s%s%s%s",
                property.rentPrice, core::currencyName(property.currency),
                property.rentDays, property.bedQuality,
                property.storageCapacity > 0 ? " | storage" : "",
                property.cauldronTier >= 0 ? " | cauldron" : "",
                property.forgeTier >= 0 ? " | forge" : "",
                property.garden ? " | garden" : "");
        ImGui::BeginDisabled(owned);
        if (ImGui::Button(("Buy##" + property.id).c_str())) {
            core::Command command;
            command.type = core::CommandType::BuyProperty;
            command.targetId = property.id;
            const auto result = session.execute(command);
            session.setStatus(result.message);
        }
        ImGui::EndDisabled();
        disabledTooltip("You already own this property.");
        if (!owned && property.rentPrice > 0) {
            ImGui::SameLine();
            if (ImGui::Button(("Rent##" + property.id).c_str())) {
                core::Command command;
                command.type = core::CommandType::RentProperty;
                command.targetId = property.id;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
        }
        if (owned) {
            const auto& held = state.ownedProperties.at(property.id);
            ImGui::SameLine();
            ImGui::TextDisabled(held.rented ? "(rented)" : "(owned)");
        }
    }
    ImGui::TextDisabled("Enter an owned or rented property from its town-map lot to manage it.");
    endPanel();
}

void WorldScreen::drawExchange(app::GameSession& session, const registry::TownDefinition& town,
                               const registry::TownBuildingDefinition& building, bool available) {
    (void)building;
    const auto& balance = session.balance();
    const auto* tier = session.data().townTier(town.tierId);
    if (!tier || !tier->exchange.enabled) {
        ImGui::TextDisabled("There is no spirit-stone exchange in this town.");
        return;
    }
    session.towns().ensureExchange(session.state());
    auto& character = session.character();
    const auto& exchange = session.state().townExchange[town.id];
    const auto buy = session.towns().exchangeBuyPrice(session.state(), town.id);
    const auto sell = session.towns().exchangeSellPrice(session.state(), town.id);
    const double reserveBuy = systems::MarketEngine::exchangeBuyMultiplier(
        session.state(), town.id, *tier);
    const double reserveSell = systems::MarketEngine::exchangeSellMultiplier(
        session.state(), town.id, *tier);
    if (reserveBuy > 1.001 || reserveSell < 0.999)
        ImGui::TextDisabled("Reserve pressure: buying x%.2f, selling x%.2f — low reserves "
            "move rates against the player and refill daily.", reserveBuy, reserveSell);

    sectionHeader("Rates");
    if (ImGui::BeginTable("##exchange-rates", 2,
            ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        const struct RateRow { const char* label; std::string value; } rows[] = {
            {"Baseline", std::to_string(balance.exchange.goldPerSpiritStone) + " gold / stone"},
            {"Buy price", core::formatPrice(buy) + " / stone"},
            {"Sell price", core::formatPrice(sell) + " / stone"},
            {"Stones in reserve", std::to_string(exchange.spiritStonesAvailable)},
            {"Gold in reserve", std::to_string(exchange.goldReserve)},
        };
        for (const auto& row : rows) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", row.label);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(row.value.c_str());
        }
        ImGui::EndTable();
    }

    sectionHeader("Trade");
    ImGui::SetNextItemWidth(140.0f);
    ImGui::InputInt("Spirit stones", &exchangeStones_);
    exchangeStones_ = std::clamp(exchangeStones_, 1,
        std::max(1, balance.exchange.maximumStonesPerTransaction));
    ImGui::Text("Buy cost: %d gold | Sell payout: %d gold",
        buy.amount * exchangeStones_, sell.amount * exchangeStones_);

    const bool canBuy = available && exchange.spiritStonesAvailable >= exchangeStones_ &&
        character.goldCoins >= buy.amount * exchangeStones_;
    const char* buyReason = !available ? "The exchange is closed right now."
        : exchange.spiritStonesAvailable < exchangeStones_
            ? "The town does not have that many spirit stones."
        : character.goldCoins < buy.amount * exchangeStones_ ? "Not enough gold." : nullptr;
    if (actionButton("Buy stones", ActionVariant::Primary, ImVec2(150.0f, 0.0f), canBuy,
            buyReason)) {
        core::Command command;
        command.type = core::CommandType::ExchangeGoldForSpiritStones;
        command.locationId = town.id;
        command.amount = static_cast<double>(exchangeStones_);
        session.setStatus(session.execute(command).message);
    }
    ImGui::SameLine();
    const bool canSell = available && character.spiritStones >= exchangeStones_ &&
        exchange.goldReserve >= sell.amount * exchangeStones_;
    const char* sellReason = !available ? "The exchange is closed right now."
        : character.spiritStones < exchangeStones_ ? "Not enough spirit stones."
        : exchange.goldReserve < sell.amount * exchangeStones_
            ? "The town does not have enough gold in reserve." : nullptr;
    if (actionButton("Sell stones", ActionVariant::Secondary, ImVec2(150.0f, 0.0f), canSell,
            sellReason)) {
        core::Command command;
        command.type = core::CommandType::ExchangeSpiritStonesForGold;
        command.locationId = town.id;
        command.amount = static_cast<double>(exchangeStones_);
        session.setStatus(session.execute(command).message);
    }

    sectionHeader("Denominations");
    struct Conversion { const char* from; const char* to; int count; const char* label; };
    static const Conversion conversions[] = {
        {"spirit_stone_mid", "spirit_stone_low", 1, "Break 1 Mid"},
        {"spirit_stone_low", "spirit_stone_mid", 10, "Make 1 Mid"},
        {"spirit_stone_high", "spirit_stone_mid", 1, "Break 1 High"},
        {"spirit_stone_mid", "spirit_stone_high", 10, "Make 1 High"},
        {"spirit_stone_supreme", "spirit_stone_high", 1, "Break 1 Supreme"},
        {"spirit_stone_high", "spirit_stone_supreme", 10, "Make 1 Supreme"}};
    if (ImGui::BeginTable("##stone-conversions", 3,
            ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Conversion");
        ImGui::TableSetupColumn("Carried", ImGuiTableColumnFlags_WidthFixed, 110.0f);
        ImGui::TableSetupColumn("##action", ImGuiTableColumnFlags_WidthFixed, 100.0f);
        ImGui::TableHeadersRow();
        for (const auto& conversion : conversions) {
            ImGui::PushID(conversion.label);
            const auto* stack = character.inventory.stackFor(conversion.from);
            const int have = stack ? stack->quantity : 0;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(conversion.label);
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%d / %d", have, conversion.count);
            ImGui::TableNextColumn();
            const bool enough = have >= conversion.count;
            if (actionButton("Convert", ActionVariant::Secondary, ImVec2(-1.0f, 0.0f), enough,
                    enough ? nullptr : "Not enough stones of that denomination.")) {
                core::Command command;
                command.type = core::CommandType::ConvertStones;
                command.targetId = conversion.from;
                command.specElementId = conversion.to;
                command.amount = static_cast<double>(conversion.count);
                command.locationId = town.id;
                session.setStatus(session.execute(command).message);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void WorldScreen::drawMarketPanel(app::GameSession& session, const registry::TownDefinition& town,
                                  const registry::TownBuildingDefinition& building, bool available) {
    (void)building;
    auto& state = session.state();
    const auto& data = session.data();
    const auto& balance = session.balance();

    sectionHeader("Local prices");
    const auto marketIt = state.townMarkets.find(town.id);
    if (marketIt == state.townMarkets.end() || marketIt->second.categories.empty()) {
        ImGui::TextDisabled("The local market is steady at authored baseline prices.");
        ImGui::TextDisabled("Buying here tightens supply; selling here adds supply and softens prices.");
    } else {
        std::vector<std::string> categories;
        for (const auto& [category, entry] : marketIt->second.categories) {
            (void)entry;
            categories.push_back(category);
        }
        std::sort(categories.begin(), categories.end());
        if (ImGui::BeginTable("##market-categories", 4,
                ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Category");
            ImGui::TableSetupColumn("Price index");
            ImGui::TableSetupColumn("Trend");
            ImGui::TableSetupColumn("Condition");
            ImGui::TableHeadersRow();
            for (const auto& category : categories) {
                const auto& entry = marketIt->second.categories.at(category);
                double previous = 1.0;
                bool havePrevious = false;
                for (auto it = marketIt->second.history.rbegin();
                     it != marketIt->second.history.rend(); ++it) {
                    if (it->category != category) continue;
                    if (!havePrevious) previous = it->index;
                    else break;
                    havePrevious = true;
                }
                const double delta = entry.pressure - (havePrevious ? previous : entry.pressure);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(category.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("x%.2f", entry.pressure);
                ImGui::TableNextColumn();
                ImGui::TextColored(delta > 0.005 ? tokens::Cinnabar
                        : delta < -0.005 ? tokens::Success : tokens::Paper500,
                    "%s", delta > 0.005 ? "rising" : delta < -0.005 ? "easing" : "steady");
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", entry.pressure > 1.08 ? "scarce / strong demand"
                    : entry.pressure < 0.92 ? "well supplied" : "balanced");
            }
            ImGui::EndTable();
        }
        const auto& history = marketIt->second.history;
        if (!history.empty()) {
            ImGui::TextDisabled("Recent recorded price points:");
            const std::size_t start = history.size() > 5 ? history.size() - 5 : 0;
            for (std::size_t i = start; i < history.size(); ++i)
                ImGui::BulletText("Day %lld: %s x%.2f", history[i].day,
                    history[i].category.c_str(), history[i].index);
        }
    }

    sectionHeader("Caravans");
    bool anyCaravan = false;
    for (const auto& caravan : state.caravans) {
        if (caravan.originTownId != town.id && caravan.destinationTownId != town.id) continue;
        anyCaravan = true;
        std::string cargoText;
        for (const auto& cargo : caravan.cargo) {
            if (!cargoText.empty()) cargoText += ", ";
            cargoText += std::to_string(cargo.quantity) + "x " + cargo.itemId;
        }
        ImGui::Text("%s: %s -> %s | %s | arrives day %lld | %s", caravan.id.c_str(),
            caravan.originTownId.c_str(), caravan.destinationTownId.c_str(),
            caravan.status.c_str(), caravan.arriveDay, cargoText.c_str());
    }
    if (!anyCaravan) ImGui::TextDisabled("No caravans are currently routed through this town.");
    {
        std::vector<const registry::TownDefinition*> origins;
        for (const auto& entry : data.towns())
            if (entry.id != town.id) origins.push_back(&entry);
        if (!origins.empty()) {
            marketCaravanOrigin_ = std::clamp(marketCaravanOrigin_, 0,
                static_cast<int>(origins.size()) - 1);
            std::vector<const char*> names;
            for (const auto* entry : origins) names.push_back(entry->name.c_str());
            ImGui::SetNextItemWidth(220.0f);
            ImGui::Combo("Origin town##market-caravan", &marketCaravanOrigin_, names.data(),
                static_cast<int>(names.size()));
            ImGui::SameLine();
            if (actionButton("Dispatch caravan", ActionVariant::Secondary, ImVec2(0.0f, 0.0f),
                    available, available ? nullptr : "The market is closed right now.")) {
                std::string message;
                session.dispatchCaravan(origins[static_cast<std::size_t>(marketCaravanOrigin_)]->id,
                    town.id, message);
                session.setStatus(message);
            }
            ImGui::TextDisabled("Caravans add real supply on arrival and top up only goods "
                "already on local shelves; new goods wait for the next restock.");
        }
    }

    sectionHeader("Buy orders");
    const auto ordersIt = state.buyOrders.find(town.id);
    bool anyOpenOrder = false;
    if (ordersIt != state.buyOrders.end()) {
        for (const auto& order : ordersIt->second) {
            if (order.fulfilled || order.expired) continue;
            anyOpenOrder = true;
            const auto itemFound = session.items().items().find(order.itemId);
            const std::string itemName = itemFound != session.items().items().end()
                ? itemFound->second.name : (order.itemId.empty() ? order.category : order.itemId);
            const auto* stack = order.itemId.empty()
                ? nullptr : session.character().inventory.stackFor(order.itemId);
            if (order.itemId.empty()) {
                for (const auto& candidate : session.character().inventory.stacks)
                    if (const auto def = session.items().items().find(candidate.itemId);
                        def != session.items().items().end() &&
                        def->second.category == order.category && candidate.quantity > 0) {
                        stack = &candidate;
                        break;
                    }
            }
            const int amount = stack == nullptr ? 0 : std::min(stack->quantity, order.remaining);
            ImGui::PushID(order.id.c_str());
            ImGui::Text("%s: wants %d more x %s at %d gold each (expires day %lld)%s",
                order.id.c_str(), order.remaining, itemName.c_str(), order.unitPrice,
                order.expiresDay,
                order.issuerNpcId.empty() ? "" : (" — posted by " + order.issuerNpcId).c_str());
            const bool canFulfil = available && stack != nullptr && amount > 0;
            const char* reason = !available ? "The market is closed."
                : stack == nullptr ? "You carry none of those goods."
                : amount <= 0 ? "That order is already filled." : nullptr;
            if (actionButton(("Fulfil##" + order.id).c_str(), ActionVariant::Primary,
                    ImVec2(0.0f, 0.0f), canFulfil, reason)) {
                std::string message;
                session.fulfilBuyOrder(town.id, order.id, stack->itemId, amount, message);
                session.setStatus(message);
            }
            ImGui::PopID();
        }
    }
    if (!anyOpenOrder) ImGui::TextDisabled("No open local buy orders. New ones appear on daily ticks.");

    sectionHeader("Auction house");
    if (!session.marketAuctionAvailable(town.id)) {
        ImGui::TextDisabled("Auctions need a market town or an authored auction house.");
        return;
    }
    bool anyListing = false;
    for (auto& listing : state.auctionListings) {
        if (listing.townId != town.id) continue;
        anyListing = true;
        const auto itemFound = session.items().items().find(listing.itemId);
        const std::string itemName = itemFound == session.items().items().end()
            ? listing.itemId : itemFound->second.name;
        ImGui::PushID(listing.id.c_str());
        ImGui::Text("%s: %dx %s | min %d | bid %d%s | closes day %lld%s",
            listing.id.c_str(), listing.quantity, itemName.c_str(), listing.minimumBid,
            listing.currentBid,
            listing.currentBidderId.empty() ? "" : (" by " + listing.currentBidderId).c_str(),
            listing.closeDay,
            listing.settled ? (listing.sold ? " — sold" : " — closed, unsold") : "");
        if (!listing.settled) {
            if (listing.sellerId == "player") {
                ImGui::TextDisabled("Your escrowed listing. Proceeds are paid after the house fee.");
            } else {
                int suggested = std::max(listing.minimumBid, listing.currentBid + 1);
                auto& input = auctionBids_[listing.id];
                if (input < suggested) input = suggested;
                ImGui::SetNextItemWidth(120.0f);
                ImGui::InputInt("Bid (gold)", &input);
                input = std::max(suggested, input);
                ImGui::SameLine();
                const bool canBid = available && session.character().goldCoins >= input;
                if (actionButton(("Place bid##" + listing.id).c_str(), ActionVariant::Primary,
                        ImVec2(0.0f, 0.0f), canBid,
                        !available ? "The auction house is closed." : "Not enough gold.")) {
                    std::string message;
                    session.placeAuctionBid(listing.id, input, message);
                    session.setStatus(message);
                }
            }
        }
        ImGui::PopID();
        ImGui::Separator();
    }
    if (!anyListing) ImGui::TextDisabled("No auction listings in this town.");

    ImGui::TextDisabled("List goods at auction (escrowed until sale or close):");
    std::vector<const core::InventoryStack*> listable;
    for (const auto& stack : session.character().inventory.stacks) {
        if (stack.quantity <= 0 || stack.itemId == core::GoldCoinItemId) continue;
        const auto itemFound = session.items().items().find(stack.itemId);
        if (itemFound == session.items().items().end()) continue;
        if (itemFound->second.unique || !itemFound->second.shopEligible) continue;
        listable.push_back(&stack);
    }
    bool selectedStillHeld = false;
    for (const auto* stack : listable)
        if (stack->itemId == auctionItemId_) selectedStillHeld = true;
    if (!selectedStillHeld) auctionItemId_.clear();
    for (const auto* stack : listable) {
        const auto def = session.items().items().find(stack->itemId);
        const std::string label = (def != session.items().items().end() ? def->second.name : stack->itemId)
            + " x" + std::to_string(stack->quantity);
        if (ImGui::SmallButton((label + (stack->itemId == auctionItemId_ ? " [selected]" : "")
                + "##auction-pick-" + stack->itemId).c_str()))
            auctionItemId_ = stack->itemId;
        ImGui::SameLine();
    }
    if (!auctionItemId_.empty()) ImGui::NewLine();
    ImGui::TextDisabled("Selected: %s", auctionItemId_.empty()
        ? "none" : auctionItemId_.c_str());
    ImGui::SetNextItemWidth(110.0f);
    ImGui::InputInt("Quantity##auction", &auctionQuantity_);
    auctionQuantity_ = std::clamp(auctionQuantity_, 1, 999);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f);
    ImGui::InputInt("Minimum bid##auction", &auctionMinBid_);
    auctionMinBid_ = std::clamp(auctionMinBid_, 1, 100000000);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    ImGui::InputInt("Days##auction", &auctionDuration_);
    auctionDuration_ = std::clamp(auctionDuration_, 1, 14);
    const bool canList = available && !auctionItemId_.empty();
    if (actionButton("List at auction", ActionVariant::Primary, ImVec2(160.0f, 0.0f),
            canList, !available ? "The auction house is closed." : "Select goods to list.")) {
        std::string message;
        session.createAuctionListing(town.id, auctionItemId_, auctionQuantity_,
            auctionMinBid_, auctionDuration_, message);
        session.setStatus(message);
    }
    if (balance.exchange.goldPerSpiritStone > 0) {
        ImGui::TextDisabled("House fee: 10%% of winning bid. NPC bidders are budget-limited "
            "by their carried gold and catalog valuation.");
    }
}

void WorldScreen::drawBuildingList(app::GameSession& session, const registry::TownDefinition& town,
                                   float width, float height) {
    beginPanel("world-town-buildings", nullptr, ImVec2(width, height), true);
    for (const auto& building : town.buildings) {
        std::string availability;
        const bool open = session.towns().serviceAvailable(session.state(), town, building.id,
            availability);
        const auto activities = session.towns().activityIdsForBuilding(town, building.id);
        const bool arena = building.serviceType == "training_arena";
        int approachX = -1;
        int approachY = -1;
        int walkMinutes = -1;
        if (terra::systems::TownMapEngine::doorApproach(town, building, approachX, approachY)) {
            const auto& space = session.townSpace();
            walkMinutes = terra::systems::TownMapEngine::walkingMinutes(town,
                space.playerGridX, space.playerGridY, approachX, approachY);
        }
        std::string label = building.name;
        if (arena) label += "  [training]";
        if (walkMinutes >= 0) label += "  (" + std::to_string(walkMinutes) + " min)";
        if (!open) label += "  (closed)";
        if (ImGui::Selectable(label.c_str(), building.id == selectedBuildingId_))
            selectedBuildingId_ = building.id;
        if (ImGui::IsItemHovered()) {
            const auto* definition = findBuildingDefinition(session.data(), building.buildingId);
            std::string tooltip = building.serviceType;
            if (definition && !definition->description.empty())
                tooltip += "\n" + definition->description;
            if (!activities.empty()) tooltip += "\nActivities available";
            if (walkMinutes >= 0)
                tooltip += "\n" + std::to_string(walkMinutes) + " minutes on foot";
            if (!open && !availability.empty()) tooltip += "\n" + availability;
            ImGui::SetTooltip("%s", tooltip.c_str());
        }
        ImGui::TextDisabled("  %s%s", building.serviceType.c_str(),
            activities.empty() ? "" : " | activities");
    }
    endPanel();
}

void WorldScreen::drawBuildingDetail(app::GameSession& session, app::AppScreen& screen,
                                     const registry::TownDefinition& town, float width,
                                     float height) {
    beginPanel("world-town-detail", nullptr, ImVec2(width, height), true);
    const auto* building = findTownBuilding(town, selectedBuildingId_);
    if (!building) {
        ImGui::TextDisabled("Select a building to inspect its services.");
        endPanel();
        return;
    }
    if (building->serviceType == "property_lot") {
        const std::string propertyId = building->id.rfind("property:", 0) == 0
            ? building->id.substr(std::string("property:").size()) : std::string{};
        const auto* prop = session.data().property(propertyId);
        const bool owned = session.state().ownedProperties.contains(propertyId);
        ImGui::TextColored(tokens::Gold500, "%s", building->name.c_str());
        ImGui::TextDisabled("Property lot");
        if (prop) {
            ImGui::Text("%s | %s%s", prop->name.c_str(), prop->kind.c_str(),
                prop->landSize.empty() ? "" : (" | " + prop->landSize + " land").c_str());
            ImGui::TextWrapped("%s", prop->description.c_str());
        }
        if (owned) {
            ImGui::TextColored(tokens::Success, "Owned or rented by you.");
            if (session.atProperty(propertyId)) {
                if (ImGui::Button(("Open Home panel##" + propertyId).c_str()))
                    propertyViewOpen_ = true;
            } else if (ImGui::Button(("Enter property##" + propertyId).c_str())) {
                core::Command command;
                command.type = core::CommandType::EnterBuilding;
                command.targetId = building->id;
                session.setStatus(session.execute(command).message);
            }
            ImGui::TextDisabled("Entering walks to the gate if needed, then opens home management.");
        } else {
            ImGui::TextDisabled("Buy or rent this lot from Civic > Property registry.");
        }
        endPanel();
        return;
    }
    const auto* definition = findBuildingDefinition(session.data(), building->buildingId);
    std::string availability;
    const bool available = session.towns().serviceAvailable(session.state(), town, building->id,
        availability);
    ImGui::TextColored(tokens::Gold500, "%s", building->name.c_str());
    ImGui::TextDisabled("%s", building->serviceType.c_str());
    if (!building->organizationId.empty()) {
        for (const auto& organization : session.data().organizations()) {
            if (organization.id != building->organizationId) continue;
            const bool headquarters = organization.headquartersBuildingId == building->id;
            ImGui::TextColored(tokens::Jade300, "%s of %s",
                headquarters ? "Headquarters" : "Chapter", organization.name.c_str());
            break;
        }
    }
    if (definition) ImGui::TextWrapped("%s", definition->description.c_str());
    if (!available) ImGui::TextColored(tokens::Warning, "%s", availability.c_str());

    const core::Npc* keeper = findNpc(session.state(), building->npcId);
    if (keeper) {
        const bool working = keeper->currentLocationId == keeper->workplaceId;
        ImGui::Text("Keeper: %s - %s", keeper->character.name.c_str(),
            working ? "working" : "away");
        if (!keeper->dialogue.empty()) ImGui::TextDisabled("\"%s\"", keeper->dialogue.c_str());
    }
    ImGui::Separator();
    sectionHeader("Services");

    if (building->serviceType == "tavern") {
        drawTavernMealAndLodging(session, town, *building, available);
        if (ImGui::CollapsingHeader("Pantry and provisions", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!available)
                ImGui::TextColored(tokens::Warning, "%s", availability.c_str());
            if (ImGui::CollapsingHeader("Buy", ImGuiTreeNodeFlags_DefaultOpen))
                drawShopServices(session, town, *building, available, 1);
            if (ImGui::CollapsingHeader("Sell", ImGuiTreeNodeFlags_DefaultOpen))
                drawShopServices(session, town, *building, available, 2);
        }
        drawTavernLife(session, town, *building);
    } else if (building->serviceType == "training_arena") {
        drawTrainingArena(session, screen, town, *building, keeper, available);
    } else if (building->serviceType == "exchange") {
        drawExchange(session, town, *building, available);
    } else if (building->serviceType == "farm") {
        const core::FarmState* farm = session.farmForTarget(building->id);
        int ready = 0;
        int growing = 0;
        int empty = 0;
        if (farm != nullptr) {
            for (const auto& cell : farm->cells) {
                if (cell.stage == core::FarmStage::Ready) ++ready;
                else if (cell.cropItemId.empty()) ++empty;
                else ++growing;
            }
        }
        ImGui::Text("%d ready | %d growing | %d empty",
            ready, growing, empty);
        ImGui::TextDisabled("Each bed has its own crop, moisture, fertility, weeds, and pests.");
        if (ImGui::Button(("Open farm##" + building->id).c_str())) {
            farmPanel_.open(building->id);
        }
    } else if (building->serviceType == "town_hall") {
        ImGui::TextDisabled("The civic office (records, contracts, property) is in the Civic Office tab. Jobs are taken at their source buildings and locations.");
    } else if (isTradeBuilding(*building) || !building->stockItemIds.empty()) {
        if (ImGui::CollapsingHeader("Buy", ImGuiTreeNodeFlags_DefaultOpen))
            drawShopServices(session, town, *building, available, 1);
        if (ImGui::CollapsingHeader("Sell", ImGuiTreeNodeFlags_DefaultOpen))
            drawShopServices(session, town, *building, available, 2);
        if (building->serviceType == "market" || building->serviceType == "spirit_market") {
            if (ImGui::CollapsingHeader("Market ledger, caravans & trade board"))
                drawMarketPanel(session, town, *building, available);
        }
    } else {
        ImGui::TextDisabled("This building offers no trade or services.");
    }

    if (building->serviceType == "town_hall") {
        endPanel();
        return;
    }
    const auto activityIds = session.towns().activityIdsForBuilding(town, building->id);
    if (!activityIds.empty()) {
        ImGui::Separator();
        ImGui::TextColored(tokens::Success, "Activities here");
        ImGui::TextDisabled("Enter the building to take work inside.");
        for (const auto& activityId : activityIds) {
            drawActivityOffer(session, activityId, building->id, "", false,
                "Enter the building to take work.", false);
        }
    } else if (building->serviceType != "training_arena") {
        ImGui::Separator();
        ImGui::TextDisabled("No activities are offered here.");
    }
    endPanel();
}

void WorldScreen::drawTrainingArena(app::GameSession& session, app::AppScreen& screen,
                                    const registry::TownDefinition& town,
                                    const registry::TownBuildingDefinition& building,
                                    const core::Npc* trainer, bool available) {
    (void)town;
    ImGui::TextColored(tokens::Gold500, "Fighting group: %s",
        building.fightingGroup.empty()
            ? (trainer && !trainer->fightingGroup.empty() ? trainer->fightingGroup.c_str() : "Independent")
            : building.fightingGroup.c_str());
    if (!trainer) {
        ImGui::TextDisabled("No trainer is assigned to this arena.");
        return;
    }
    const bool working = trainer->currentLocationId == trainer->workplaceId;
    ImGui::Text("Trainer: %s - %s", trainer->character.name.c_str(),
        working ? "present" : "away");
    if (!trainer->dialogue.empty()) ImGui::TextDisabled("\"%s\"", trainer->dialogue.c_str());
    ImGui::BeginDisabled(!available || !working || session.state().activity.active);
    if (ImGui::Button("Enter monthly tournament")) {
        core::Command command;
        command.type = core::CommandType::EnterTournament;
        command.locationId = town.id;
        command.buildingId = building.id;
        command.actorId = trainer->persistentId;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::EndDisabled();
    disabledTooltip("The trainer is unavailable or away, or you are busy.");
    ImGui::SameLine();
    ImGui::TextDisabled("Once a month; winner takes the purse.");

    const auto* trainerDefinition = session.towns().townNpc(town, trainer->persistentId);
    if (trainerDefinition && !trainerDefinition->techniqueOffers.empty()) {
        ImGui::Separator();
        ImGui::Text("Direct technique lessons");
        const auto& learner = session.character();
        for (const auto& offer : trainerDefinition->techniqueOffers) {
            const auto* technique = session.data().technique(offer.techniqueId);
            if (!technique) continue;
            const bool known = std::find(learner.learnedCombatSkills.begin(),
                learner.learnedCombatSkills.end(), technique->id) !=
                learner.learnedCombatSkills.end();
            ImGui::PushID((std::string{"offer_"} + offer.techniqueId).c_str());
            if (known) {
                ImGui::TextColored(tokens::Success, "%s - learned", technique->name.c_str());
            } else {
                ImGui::Text("%s - %s%s", technique->name.c_str(),
                    core::formatCurrency({offer.price, offer.currency}).c_str(),
                    offer.minimumFavor > 0
                        ? (" | favor " + std::to_string(offer.minimumFavor)).c_str()
                        : "");
                ImGui::SameLine();
                const bool canLearn = available && working &&
                    !session.state().activity.active;
                ImGui::BeginDisabled(!canLearn);
                if (ImGui::SmallButton("Learn")) {
                    core::Command command;
                    command.type = core::CommandType::LearnCombatTechnique;
                    command.targetId = technique->id;
                    command.actorId = trainer->persistentId;
                    command.buildingId = building.id;
                    command.locationId = session.state().currentTownId;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
                ImGui::EndDisabled();
                disabledTooltip("The trainer is unavailable or away, or you are busy.");
            }
            ImGui::PopID();
        }
    }
    std::vector<std::string> styleIds;
    if (trainerDefinition) {
        for (const auto& offer : trainerDefinition->combatStyleOffers)
            if (std::find(styleIds.begin(), styleIds.end(), offer.styleId) == styleIds.end())
                styleIds.push_back(offer.styleId);
    }
    if (styleIds.empty()) {
        for (const auto& [styleId, level] : trainer->combatStyleLevels) {
            (void)level;
            styleIds.push_back(styleId);
        }
    }
    std::sort(styleIds.begin(), styleIds.end(), [&session](const auto& a, const auto& b) {
        const auto* styleA = session.data().combatStyle(a);
        const auto* styleB = session.data().combatStyle(b);
        return (styleA ? styleA->name : a) < (styleB ? styleB->name : b);
    });
    if (styleIds.empty()) {
        ImGui::TextDisabled("This trainer teaches no combat styles.");
        return;
    }
    if (std::find(styleIds.begin(), styleIds.end(), selectedArenaStyleId_) == styleIds.end())
        selectedArenaStyleId_ = styleIds.front();

    std::vector<std::string> styleNames;
    int styleIndex = 0;
    for (std::size_t i = 0; i < styleIds.size(); ++i) {
        const auto* style = session.data().combatStyle(styleIds[i]);
        styleNames.push_back(style ? style->name : styleIds[i]);
        if (styleIds[i] == selectedArenaStyleId_) styleIndex = static_cast<int>(i);
    }
    std::vector<const char*> styleNamePointers;
    for (const auto& name : styleNames) styleNamePointers.push_back(name.c_str());
    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::Combo("Style", &styleIndex, styleNamePointers.data(),
        static_cast<int>(styleNamePointers.size())))
        selectedArenaStyleId_ = styleIds[static_cast<std::size_t>(styleIndex)];

    const auto* style = session.data().combatStyle(selectedArenaStyleId_);
    const registry::CombatStyleTrainingOffer* offer = nullptr;
    if (trainerDefinition) {
        for (const auto& candidate : trainerDefinition->combatStyleOffers)
            if (candidate.styleId == selectedArenaStyleId_) {
                offer = &candidate;
                break;
            }
    }
    const int trainerCap = offer ? offer->maximumRank
        : (trainer->combatStyleLevels.contains(selectedArenaStyleId_)
            ? trainer->combatStyleLevels.at(selectedArenaStyleId_) : 0);
    if (!style || trainerCap <= 0) {
        ImGui::TextDisabled("That style is not taught here.");
        return;
    }
    const auto& character = session.character();
    const int level = session.combatStyles().levelFor(character, style->id);
    const double experience = session.combatStyles().experienceFor(character, style->id);
    const auto* currentLevel = session.combatStyles().levelEntry(*style, level);
    const auto* nextLevel = session.combatStyles().levelEntry(*style, level + 1);
    const double currentThreshold = currentLevel ? currentLevel->experienceRequired : 0.0;
    const double nextThreshold = nextLevel ? nextLevel->experienceRequired : currentThreshold;
    const float progress = nextLevel && nextThreshold > currentThreshold
        ? static_cast<float>(std::clamp((experience - currentThreshold) /
            (nextThreshold - currentThreshold), 0.0, 1.0)) : 1.0f;
    ImGui::Text("Rank %d - %s", level, currentLevel ? currentLevel->name.c_str() : "Untrained");
    ImGui::SameLine();
    ImGui::TextDisabled("(trainer cap %d)", trainerCap);
    ImGui::ProgressBar(progress, ImVec2(260.0f, 0.0f), "");
    ImGui::TextDisabled("%.0f / %.0f XP to next rank", experience,
        nextLevel ? nextThreshold : experience);
    ImGui::Text("Passive: +%.0f%% damage, +%.0f%% speed, +%.0f%% defense, -%.0f%% stamina cost",
        style->bonusPerLevel.damage * level * 100.0, style->bonusPerLevel.speed * level * 100.0,
        style->bonusPerLevel.physicalDefense * level * 100.0,
        style->bonusPerLevel.staminaCostReduction * level * 100.0);
    if (offer) {
        ImGui::TextDisabled("Training: %d %s/hour | Lessons: %s",
            offer->trainingCostPerHour, core::currencyName(offer->trainingCurrency),
            core::formatCurrency({offer->baseLessonCost, offer->lessonCurrency}).c_str());
    }

    const bool canTrain = available && working && !session.state().activity.active &&
        level < trainerCap;
    ImGui::BeginDisabled(!canTrain);
    if (ImGui::Button(("Train 1 h##" + style->id).c_str())) {
        core::Command command;
        command.type = core::CommandType::BeginActivity;
        command.activityKind = core::ActivityKind::CombatStyleTraining;
        command.targetId = style->id;
        command.actorId = trainer->persistentId;
        command.buildingId = building.id;
        command.locationId = session.state().currentTownId;
        command.amount = 1.0;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::SameLine();
    if (ImGui::Button(("Train 8 h##" + style->id).c_str())) {
        core::Command command;
        command.type = core::CommandType::BeginActivity;
        command.activityKind = core::ActivityKind::CombatStyleTraining;
        command.targetId = style->id;
        command.actorId = trainer->persistentId;
        command.buildingId = building.id;
        command.locationId = session.state().currentTownId;
        command.amount = 8.0;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::EndDisabled();
    disabledTooltip("You cannot train this style right now.");
    if (level >= trainerCap)
        ImGui::TextDisabled("This instructor cannot take you beyond rank %d.", trainerCap);
    else if (!working)
        ImGui::TextDisabled("The trainer is away; return during working hours.");

    ImGui::SameLine();
    ImGui::BeginDisabled(!available || !working || session.state().activity.active);
    if (ImGui::Button(("Spar with " + trainer->character.name + "##" + style->id).c_str())) {
        std::string message;
        if (session.beginSparring(trainer->persistentId, style->id, message)) {
            session.setStatus(message);
            screen = app::AppScreen::Sparring;
        } else {
            session.setStatus(message);
        }
    }
    ImGui::EndDisabled();
    disabledTooltip("The trainer is unavailable or away, or you are busy.");

    ImGui::Separator();
    ImGui::Text("Techniques");
    for (const auto& unlock : style->unlocks) {
        const auto* technique = session.data().technique(unlock.techniqueId);
        if (!technique) continue;
        const bool known = std::find(character.learnedCombatSkills.begin(),
            character.learnedCombatSkills.end(), technique->id) !=
            character.learnedCombatSkills.end();
        ImGui::PushID((style->id + unlock.techniqueId).c_str());
        if (known) {
            ImGui::TextColored(tokens::Success, "%s - learned",
                technique->name.c_str());
        } else {
            int lessonCost = offer ? offer->baseLessonCost : unlock.learnCost;
            core::Currency lessonCurrency = offer ? offer->lessonCurrency : core::Currency::Gold;
            if (offer) {
                const auto override = offer->techniqueLessonCosts.find(technique->id);
                if (override != offer->techniqueLessonCosts.end()) lessonCost = override->second;
            }
            ImGui::Text("%s - rank %d, %s", technique->name.c_str(), unlock.level,
                core::formatCurrency({lessonCost, lessonCurrency}).c_str());
            ImGui::SameLine();
            const bool unlocked = level >= unlock.level;
            const bool teachable = trainerCap >= unlock.level;
            ImGui::BeginDisabled(!unlocked || !teachable || !working || !available);
            if (ImGui::SmallButton("Learn")) {
                core::Command command;
                command.type = core::CommandType::LearnCombatTechnique;
                command.targetId = technique->id;
                command.actorId = trainer->persistentId;
                command.buildingId = building.id;
                command.locationId = session.state().currentTownId;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::EndDisabled();
            disabledTooltip("This technique is locked, not taught here, or the trainer is unavailable.");
            if (!unlocked) {
                ImGui::SameLine();
                ImGui::TextDisabled("requires %s rank %d", style->name.c_str(), unlock.level);
            } else if (!teachable) {
                ImGui::SameLine();
                ImGui::TextDisabled("this trainer cannot teach it");
            }
        }
        ImGui::PopID();
    }
}

void WorldScreen::drawPeoplePanel(app::GameSession& session, const registry::TownDefinition& town,
                                  float height) {
    beginPanel("world-town-people", nullptr, ImVec2(0.0f, height), true);
    const auto& state = session.state();
    int shown = 0;
    for (const auto& npc : state.world.npcs) {
        if (npc.settlementId != town.id || !npc.alive) continue;
        ++shown;
        ImGui::PushID(npc.persistentId.c_str());
        ImGui::Text("%s", npc.character.name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("- %s", npc.occupation.c_str());
        ImGui::TextDisabled("%s | %s | %s", session.npcPresence(npc).c_str(),
            session.npcMood(npc).c_str(),
            session.favorTierName(session.favorTier(npc.persistentId)).c_str());
        if (!npc.goal.empty()) ImGui::TextDisabled("Now: %s", npc.goal.c_str());
        if (npc.request.active)
            ImGui::TextColored(tokens::Gold500, "%s", npc.request.accepted
                ? "You are helping them with an errand."
                : "They have an errand to ask of you.");
        if (ImGui::SmallButton("Speak##open"))
            openNpcConversation(session, npc.persistentId);
        ImGui::SameLine();
        if (ImGui::SmallButton("Gift##open")) {
            pendingGiftNpcId_ = npc.persistentId;
            giftPickerOpen_ = true;
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    if (shown == 0) ImGui::TextDisabled("No one is about.");
    endPanel();
    drawGiftPicker(session);
    drawNpcDetail(session);
}

void WorldScreen::drawActivityOffer(app::GameSession& session, const std::string& activityId,
                                    const std::string& buildingId, const std::string& actorId,
                                    bool enabled, const std::string& disabledReason,
                                    bool compact) {
    const auto* activity = findActivity(session.data(), activityId);
    if (!activity) return;
    const auto& character = session.character();
    const bool alreadyActive = session.state().activity.active &&
        session.state().activity.kind == core::ActivityKind::Activity &&
        session.state().activity.targetId == activityId;
    const bool job = activity->isJob();
    const bool contract = job && activity->jobType == "contract";
    const auto& playerJob = session.playerJob();
    const bool employedHere = contract && playerJob.active &&
        playerJob.jobId == activityId && playerJob.buildingId == buildingId;
    const bool employedElsewhere = playerJob.active && !employedHere;
    const bool workedToday = job && !contract &&
        session.dailyJobWorkedToday(activityId, buildingId);
    const int staff = contract ? session.jobStaffCount(activityId, buildingId) : 0;
    const bool reserved = contract &&
        session.jobReservesPlayerSlot(activityId, buildingId);
    const bool positionFilled = contract && !reserved && !employedHere &&
        activity->jobSlots > 0 && staff >= activity->jobSlots;
    const int salary = contract ? static_cast<int>(std::lround(
        activity->salaryPerShift > 0.0 ? activity->salaryPerShift
        : activity->goldRewardPerHour * std::max(1,
            activity->shiftEndHour - activity->shiftStartHour))) : 0;
    const int shiftHours = contract ? std::max(1,
        activity->shiftEndHour - activity->shiftStartHour) : 0;
    ImGui::PushID((buildingId + actorId + activityId).c_str());
    if (compact) {
        ImGui::BeginDisabled(!enabled || session.state().activity.active ||
            employedElsewhere || positionFilled || workedToday);
        const char* label = contract
            ? (employedHere ? "Start shift" : "Apply")
            : (workedToday ? "Worked today" : "Work");
        if (ImGui::SmallButton(label)) {
            core::Command command;
            if (contract) {
                command.type = employedHere ? core::CommandType::BeginShift
                                            : core::CommandType::AcceptJob;
                command.targetId = activityId;
                command.buildingId = buildingId;
                command.actorId = actorId;
                command.locationId = session.state().currentTownId;
            } else {
                command.type = core::CommandType::BeginActivity;
                command.activityKind = core::ActivityKind::Activity;
                command.targetId = activityId;
                command.buildingId = buildingId;
                command.actorId = actorId;
                command.locationId = session.state().currentTownId;
                command.amount = static_cast<double>(std::clamp(activityHours_, 1, 168));
            }
            const auto result = session.execute(command);
            session.setStatus(result.message);
        }
        ImGui::EndDisabled();
        disabledTooltip("Unavailable here, or you are busy with another activity.");
        ImGui::PopID();
        return;
    }

    ImGui::Text("%s", activity->name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %s | %s%s", activity->category.c_str(),
        activity->jobClass.c_str(),
        job ? (contract ? " | contract" : " | daily labor") : "");
    if (!activity->employer.empty()) ImGui::TextDisabled("Employer: %s", activity->employer.c_str());
    if (contract) {
        ImGui::TextDisabled("Shift %02d:00-%02d:00 | salary %d gold | slots %d (%d filled)",
            activity->shiftStartHour, activity->shiftEndHour, salary,
            activity->jobSlots, staff);
        int applicants = 0;
        for (const auto& npc : session.state().world.npcs) {
            if (!npc.alive || npc.settlementId != session.state().currentTownId) continue;
            if (!npc.jobId.empty() || !npc.workplaceId.empty()) continue;
            if (npc.character.age < 16 || npc.lifeStage == "child") continue;
            ++applicants;
        }
        ImGui::TextDisabled("Job seekers in town: %d", applicants);
        if (reserved) ImGui::TextDisabled("A player slot is reserved here.");
    } else if (job) {
        ImGui::TextDisabled("Daily work | base %.1f h", activity->baseHours);
    }
    ImGui::TextWrapped("%s", activity->description.c_str());
    if (!activity->attributeXpPerHour.empty()) {
        std::string rates;
        for (const auto& [attributeId, rate] : activity->attributeXpPerHour) {
            if (!rates.empty()) rates += ", ";
            rates += attributeId + " " + std::to_string(rate) + " XP/h";
        }
        ImGui::TextDisabled("XP: %s", rates.c_str());
    }
    if (activity->goldRewardPerHour > 0.0)
        ImGui::TextDisabled("Gold: %.0f / hour", activity->goldRewardPerHour);
    if (activity->completionGoldReward > 0)
        ImGui::TextDisabled("Completion gold: %d", activity->completionGoldReward);
    if (activity->completionSpiritStoneReward > 0)
        ImGui::TextDisabled("Completion spirit stones: %d", activity->completionSpiritStoneReward);
    if (activity->spiritStoneRewardPerHour > 0.0)
        ImGui::TextDisabled("Spirit stones: %.0f / hour", activity->spiritStoneRewardPerHour);
    if (!activity->toolCategory.empty())
        ImGui::TextDisabled("Tool: %s", activity->toolCategory.c_str());
    const auto trainingInfo = session.trainingFacilityInfo(activityId, buildingId,
        session.state().currentLocationId);
    if (trainingInfo.training && !trainingInfo.name.empty()) {
        ImGui::TextColored(tokens::Gold300, "Practice: %s | XP x%.2f%s",
            trainingInfo.name.c_str(), trainingInfo.xpMultiplier,
            trainingInfo.costPerHour > 0
                ? (", " + std::to_string(trainingInfo.costPerHour) + " " +
                   core::currencyName(trainingInfo.currency) + "/h").c_str()
                : " (no fee)");
    }
    int plannedHours = activityHours_;
    if (contract) {
        plannedHours = shiftHours;
        ImGui::TextDisabled("Fixed shift: planned gains use the full %d h.", shiftHours);
    } else if (job) {
        const double efficiency = session.activities().jobEfficiency(character, *activity);
        const int estimatedHours = std::max(1, static_cast<int>(std::ceil(
            activity->baseHours / std::max(0.01, efficiency))));
        std::string governing = activity->governingAttribute;
        if (governing.empty() && !activity->attributeIds.empty())
            governing = activity->attributeIds.front();
        ImGui::TextDisabled("Work %0.1f h | %s speed %.2fx | estimated %d h",
            activity->baseHours, governing.empty() ? "attribute" : governing.c_str(),
            efficiency, estimatedHours);
        plannedHours = estimatedHours;
        if (workedToday)
            ImGui::TextColored(tokens::Warning, "Already worked this job today.");
    } else {
        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputInt(("Hours##" + activityId).c_str(), &activityHours_);
        activityHours_ = std::clamp(activityHours_, 1, 168);
        plannedHours = activityHours_;
    }
    const auto projection = session.progression().estimateRates(character,
        activity->attributeXpPerHour,
        static_cast<double>(job ? (contract ? shiftHours : activity->baseHours)
                                : plannedHours) * trainingInfo.xpMultiplier);
    if (projection.success)
        ImGui::Text("Projected: %s",
            systems::AttributeProgressionEngine::formatGains(projection).c_str());
    const bool blocked = !enabled || session.state().activity.active ||
        employedElsewhere || positionFilled || (job && !contract && workedToday);
    ImGui::BeginDisabled(blocked);
    if (contract) {
        const char* label = employedHere ? "Start shift" : "Apply";
        if (ImGui::Button((std::string(label) + "##" + activityId).c_str())) {
            core::Command command;
            command.type = employedHere ? core::CommandType::BeginShift
                                        : core::CommandType::AcceptJob;
            command.targetId = activityId;
            command.buildingId = buildingId;
            command.actorId = actorId;
            command.locationId = session.state().currentTownId;
            const auto result = session.execute(command);
            session.setStatus(result.message);
        }
    } else if (ImGui::Button(("Start##" + activityId).c_str())) {
        core::Command command;
        command.type = core::CommandType::BeginActivity;
        command.activityKind = core::ActivityKind::Activity;
        command.targetId = activityId;
        command.buildingId = buildingId;
        command.actorId = actorId;
        command.locationId = session.state().currentTownId;
        command.amount = static_cast<double>(job ? activity->baseHours : plannedHours);
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::EndDisabled();
    disabledTooltip("Unavailable here, or you are busy with another activity.");
    if (alreadyActive) {
        ImGui::SameLine();
        ImGui::TextDisabled("in progress");
    } else if (employedHere) {
        ImGui::SameLine();
        if (ImGui::SmallButton(("Quit job##" + activityId).c_str())) {
            core::Command command;
            command.type = core::CommandType::QuitJob;
            session.setStatus(session.execute(command).message);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Standing %d, missed %d", playerJob.standing,
            playerJob.missedShifts);
    } else if (positionFilled) {
        ImGui::SameLine();
        ImGui::TextDisabled("Position filled by an NPC worker.");
    } else if (employedElsewhere) {
        ImGui::SameLine();
        ImGui::TextDisabled("You already hold another position.");
    } else if (!enabled && !disabledReason.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", disabledReason.c_str());
    }
    ImGui::Separator();
    ImGui::PopID();
}

void WorldScreen::drawShopServices(app::GameSession& session,
                                   const registry::TownDefinition& town,
                                   const registry::TownBuildingDefinition& building,
                                   bool available, int section) {
    const auto& state = session.state();
    const auto& character = session.character();
    if (section != 2) {
    std::vector<std::string> candidateStockIds =
        terra::systems::TownEngine::stockedItemIds(state, town.id, building);
    if (candidateStockIds.empty()) {
        emptyState("The shelves are empty; the keeper restocks over time.");
    } else {
        sectionHeader("Stock");
        if (!stockFiltersLoaded_) {
            stockFiltersLoaded_ = true;
            loadItemFilter(state, "shop_buy", stockFilter_);
            loadItemFilter(state, "shop_sell", sellFilter_);
            stockSort_ = stockFilter_.sort;
            sellSort_ = sellFilter_.sort;
        }
        stockFilter_.sort = stockSort_;
        drawItemFilterBar(stockFilter_, session.items().items(), "stock");
        drawPowerBandLegendButton("stock");
        stockSort_ = stockFilter_.sort;
        saveItemFilter(session.state(), "shop_buy", stockFilter_);
        ImGui::SameLine();
        const char* sortModes[] = {"Name", "Price", "Stock", "Power Band", "Norm. value", "Weight"};
        ImGui::SetNextItemWidth(150.0f);
        ImGui::Combo(("Sort stock##" + building.id).c_str(), &stockSort_, sortModes,
            IM_ARRAYSIZE(sortModes));
        stockFilter_.sort = stockSort_;
        saveItemFilter(session.state(), "shop_buy", stockFilter_);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100.0f);
        ImGui::InputInt("Buy amount", &buyAmount_);
        buyAmount_ = std::clamp(buyAmount_, 1, 999);
        std::vector<std::string> stockIds;
        for (const auto& itemId : candidateStockIds) {
            const auto item = session.items().items().find(itemId);
            if (item == session.items().items().end() ||
                !itemMatchesFilter(stockFilter_, item->second,
                    session.itemPowerInfo(itemId) ?
                        session.itemPowerInfo(itemId)->powerBand : std::string{})) continue;
            stockIds.push_back(itemId);
        }
        std::sort(stockIds.begin(), stockIds.end(), [&](const auto& a, const auto& b) {
            const auto itemA = session.items().items().find(a);
            const auto itemB = session.items().items().find(b);
            const std::string nameA = itemA == session.items().items().end() ? a : itemA->second.name;
            const std::string nameB = itemB == session.items().items().end() ? b : itemB->second.name;
            const bool asc = stockFilter_.ascending;
            int compare = 0;
            if (stockSort_ == 1 && itemA != session.items().items().end() &&
                itemB != session.items().items().end())
                compare = itemA->second.value < itemB->second.value ? -1
                    : itemA->second.value > itemB->second.value ? 1 : 0;
            else if (stockSort_ == 2) {
                const auto stockTown = state.townStock.find(town.id);
                int ra = 0, rb = 0;
                if (stockTown != state.townStock.end()) {
                    const auto sa = stockTown->second.find(building.id + ":" + a);
                    const auto sb = stockTown->second.find(building.id + ":" + b);
                    if (sa != stockTown->second.end()) ra = sa->second;
                    if (sb != stockTown->second.end()) rb = sb->second;
                }
                compare = ra < rb ? -1 : ra > rb ? 1 : 0;
            } else if (stockSort_ == 3) {
                const auto* infoA = session.itemPowerInfo(a);
                const auto* infoB = session.itemPowerInfo(b);
                const int rankA = infoA ? terra::systems::powerBandRank(infoA->powerBand) : 1;
                const int rankB = infoB ? terra::systems::powerBandRank(infoB->powerBand) : 1;
                compare = rankA < rankB ? -1 : rankA > rankB ? 1 : 0;
            } else if (stockSort_ == 4) {
                const double va = session.itemNormalizedValue(a);
                const double vb = session.itemNormalizedValue(b);
                compare = va < vb ? -1 : va > vb ? 1 : 0;
            } else if (stockSort_ == 5 && itemA != session.items().items().end() &&
                itemB != session.items().items().end()) {
                compare = itemA->second.weight < itemB->second.weight ? -1
                    : itemA->second.weight > itemB->second.weight ? 1 : 0;
            } else {
                compare = nameA < nameB ? -1 : nameA > nameB ? 1 : 0;
            }
            if (compare == 0) compare = a < b ? -1 : a > b ? 1 : 0;
            return asc ? compare < 0 : compare > 0;
        });
        if (ImGui::BeginTable(("stock-" + building.id).c_str(), 4,
            ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Stock");
            ImGui::TableSetupColumn("Price");
            ImGui::TableSetupColumn("Remaining");
            ImGui::TableSetupColumn("Action");
            ImGui::TableHeadersRow();
            for (const auto& itemId : stockIds) {
                const auto item = session.items().items().find(itemId);
                if (item == session.items().items().end()) continue;
                const auto stockTown = state.townStock.find(town.id);
                int remaining = 0;
                if (stockTown != state.townStock.end()) {
                    const auto stock = stockTown->second.find(building.id + ":" + itemId);
                    if (stock != stockTown->second.end()) remaining = stock->second;
                }
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ItemListRowView stockRow;
                stockRow.itemId = itemId;
                stockRow.instanceId.clear();
                stockRow.key = building.id + ":" + itemId;
                stockRow.displayName = itemListDisplayName(session, item->second, itemId);
                stockRow.rarity = itemListRarity(session, item->second);
                stockRow.category = item->second.category;
                stockRow.description = item->second.description;
                stockRow.quantity = remaining;
                stockRow.value = item->second.value;
                stockRow.weight = item->second.weight;
                drawItemListIdentityCell(stockRow, assets_, false, false);
                if (ImGui::IsItemHovered()) {
                    ImGui::BeginTooltip();
                    ImGui::TextUnformatted(item->second.name.c_str());
                    const std::string power = session.itemPowerSummary(itemId);
                    if (!power.empty()) ImGui::TextDisabled("%s", power.c_str());
                    ImGui::TextDisabled("Local market: %s",
                        systems::MarketEngine::priceReason(state, town.id, item->second).c_str());
                    drawItemComparison(session, item->second);
                    ImGui::EndTooltip();
                }
                ImGui::TableNextColumn();
                const auto price = session.towns().buyPriceQuote(state, town.id, character,
                    item->second, remaining, session.balance().town.restockQuantity);
                ImGui::Text("%s", core::formatPrice(price).c_str());
                if (state.masterMode && ImGui::IsItemHovered()) {
                    const double base = std::max(1, session.balance().town.restockQuantity);
                    const double scarcity = std::clamp(
                        (base - std::max(0, remaining)) / base, 0.0, 1.0);
                    const double scarcityFactor = 1.0 +
                        scarcity * session.balance().town.scarcityPriceScale;
                    const double reputationFactor =
                        1.0 - session.towns().reputationDiscount(character);
                    const double demandFactor = session.towns().eventDemandMultiplier(
                        state, town.id, item->second);
                    ImGui::BeginTooltip();
                    ImGui::Text("Base value: %d", item->second.value);
                    ImGui::Text("Shelf scarcity: x%.2f (%d left)", scarcityFactor, remaining);
                    if (std::abs(demandFactor - 1.0) > 1.0e-9)
                        ImGui::Text("Town demand: x%.2f", demandFactor);
                    ImGui::Text("Reputation: x%.2f", reputationFactor);
                    ImGui::Separator();
                    ImGui::Text("Total: %s", core::formatPrice(price).c_str());
                    ImGui::EndTooltip();
                }
                ImGui::TableNextColumn();
                ImGui::Text("%d", remaining);
                ImGui::TableNextColumn();
                int bulkPrice = -1;
                const int affordableBuy = session.towns().buyAffordableQuantity(state,
                    town.id, character, item->second, building.id, buyAmount_, bulkPrice);
                const bool canBuy = available && affordableBuy > 0;
                std::string buyReasonStorage;
                const char* buyReason = nullptr;
                if (!available) buyReason = "The keeper is unavailable right now.";
                else if (remaining <= 0) buyReason = "Sold out.";
                else if (affordableBuy <= 0) {
                    buyReasonStorage = "Not enough " +
                        std::string(core::currencyName(item->second.currency)) + ".";
                    buyReason = buyReasonStorage.c_str();
                }
                const std::string buyLabel = affordableBuy > 1
                    ? "Buy x" + std::to_string(affordableBuy) + "##" + building.id + itemId
                    : "Buy##" + building.id + itemId;
                if (actionButton(buyLabel.c_str(),
                        ActionVariant::Primary, ImVec2(0.0f, 0.0f), canBuy, buyReason)) {
                    core::Command command;
                    command.type = core::CommandType::BuyItem;
                    command.locationId = town.id;
                    command.buildingId = building.id;
                    command.targetId = itemId;
                    command.amount = static_cast<double>(affordableBuy);
                    session.setStatus(session.execute(command).message);
                }
            }
            ImGui::EndTable();
        }
    }
    }
    if (section == 1) return;

    if (!isTradeBuilding(building)) return;
    sectionHeader("Sell");
    if (character.inventory.stacks.empty()) {
        ImGui::TextDisabled("Nothing to sell.");
        return;
    }
    {
        std::string refusal;
        (void)refusal;
        ImGui::TextDisabled("Buys: %s (pays x%.2f)",
            [&building, this, &session] {
                const auto cats = session.towns().buyCategoriesFor(building);
                if (cats.size() == 1 && cats.front() == "*") return std::string{"everything"};
                std::string joined;
                for (const auto& cat : cats) { if (!joined.empty()) joined += ", "; joined += cat; }
                return joined;
            }().c_str(),
            session.towns().buildingSellModifier(building));
    }
    sellFilter_.sort = sellSort_;
    drawItemFilterBar(sellFilter_, session.items().items(), "sell");
    drawPowerBandLegendButton("sell");
    sellSort_ = std::clamp(sellFilter_.sort, 0, 4);
    saveItemFilter(session.state(), "shop_sell", sellFilter_);
    ImGui::SameLine();
    const char* sellSortModes[] = {"Name", "Quantity", "Value", "Norm. value", "Weight"};
    ImGui::SetNextItemWidth(150.0f);
    ImGui::Combo("Sort sell list", &sellSort_, sellSortModes, IM_ARRAYSIZE(sellSortModes));
    sellFilter_.sort = sellSort_;
    saveItemFilter(session.state(), "shop_sell", sellFilter_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100.0f);
    ImGui::InputInt("Sell amount", &sellAmount_);
    sellAmount_ = std::clamp(sellAmount_, 1, 999);
    std::vector<const core::InventoryStack*> stacks;
    for (const auto& stack : character.inventory.stacks) {
        if (stack.itemId == core::GoldCoinItemId) continue;
        const auto item = session.items().items().find(stack.itemId);
        if (item == session.items().items().end() ||
            !itemMatchesFilter(sellFilter_, item->second,
                session.itemPowerInfo(stack.itemId) ?
                    session.itemPowerInfo(stack.itemId)->powerBand : std::string{})) continue;
        stacks.push_back(&stack);
    }
    std::sort(stacks.begin(), stacks.end(), [&](const auto* a, const auto* b) {
        const auto itemA = session.items().items().find(a->itemId);
        const auto itemB = session.items().items().find(b->itemId);
        const std::string nameA = itemA == session.items().items().end() ? a->itemId : itemA->second.name;
        const std::string nameB = itemB == session.items().items().end() ? b->itemId : itemB->second.name;
        const bool asc = sellFilter_.ascending;
        int compare = 0;
        if (sellSort_ == 1) compare = a->quantity < b->quantity ? -1 : a->quantity > b->quantity ? 1 : 0;
        else if (sellSort_ == 2 && itemA != session.items().items().end() &&
            itemB != session.items().items().end())
            compare = itemA->second.value < itemB->second.value ? -1
                : itemA->second.value > itemB->second.value ? 1 : 0;
        else if (sellSort_ == 3) {
            const double va = session.itemNormalizedValue(a->itemId, a->instanceId);
            const double vb = session.itemNormalizedValue(b->itemId, b->instanceId);
            compare = va < vb ? -1 : va > vb ? 1 : 0;
        } else if (sellSort_ == 4 && itemA != session.items().items().end() &&
            itemB != session.items().items().end())
            compare = itemA->second.weight < itemB->second.weight ? -1
                : itemA->second.weight > itemB->second.weight ? 1 : 0;
        else compare = nameA < nameB ? -1 : nameA > nameB ? 1 : 0;
        if (compare == 0) compare = a->itemId < b->itemId ? -1 : a->itemId > b->itemId ? 1 : 0;
        return asc ? compare < 0 : compare > 0;
    });
    for (const auto* stack : stacks) {
        const auto item = session.items().items().find(stack->itemId);
        if (item == session.items().items().end()) continue;
        const std::string identifier = itemRowIdentifier(
            itemRowKey(stack->itemId, stack->instanceId));
        ImGui::PushID(identifier.c_str());
        const int availableQuantity = stack->instanceId.empty() ? stack->quantity : 1;
        const std::string sellName = session.materialDisplayName(stack->itemId);
        const auto resolvedView = session.itemDefinitionForStack(stack->itemId, stack->instanceId);
        const auto& sellDef = resolvedView ? *resolvedView : item->second;
        const auto sellPrice = session.towns().sellPriceQuote(state, town.id, character,
            sellDef, building);
        std::string refusal;
        const bool currencyOk = std::find(building.acceptedCurrencies.begin(),
            building.acceptedCurrencies.end(), item->second.currency) !=
            building.acceptedCurrencies.end();
        const bool accepted = currencyOk &&
            session.towns().buysCategory(building, item->second, &refusal);
        if (!currencyOk) refusal = "not traded here";
        const std::string orderHint = systems::MarketEngine::bestOrderHint(state, town.id, sellDef);
        ImGui::Text("%s x%d - %s each%s%s", sellName.empty() ? item->second.name.c_str()
                                                          : sellName.c_str(),
            availableQuantity, core::formatPrice(sellPrice).c_str(),
            accepted ? "" : (" (" + refusal + ")").c_str(),
            orderHint.empty() ? "" : (" | " + orderHint).c_str());
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(sellDef.name.c_str());
            ImGui::TextDisabled("Market: %s",
                systems::MarketEngine::priceReason(state, town.id, sellDef).c_str());
            drawItemComparison(session, sellDef, stack->instanceId);
            ImGui::EndTooltip();
        }
        ImGui::SameLine();
        const bool canSell = available && accepted;
        const char* sellReason = !available ? "The keeper is unavailable right now."
            : !accepted ? refusal.c_str() : nullptr;
        if (actionButton(("Sell##" + identifier).c_str(), ActionVariant::Secondary,
                ImVec2(0.0f, 0.0f), canSell, sellReason)) {
            core::Command command;
            command.type = core::CommandType::SellItem;
            command.buildingId = building.id;
            command.targetId = identifier;
            command.amount = static_cast<double>(std::min(sellAmount_, availableQuantity));
            session.setStatus(session.execute(command).message);
        }
        ImGui::PopID();
    }
}

void WorldScreen::drawTravelMap(app::GameSession& session) {
    const auto& state = session.state();
    const auto nodes = session.travelMapNodes();

    if (travelMapExpanded_ && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
        ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        travelMapExpanded_ = false;

    if (ImGui::Button(travelMapExpanded_ ? "Collapse map" : "Expand map"))
        travelMapExpanded_ = !travelMapExpanded_;
    ImGui::SameLine();
    if (ImGui::SmallButton("-##map-zoom")) travelMapZoom_ = std::max(0.6f, travelMapZoom_ - 0.15f);
    ImGui::SameLine();
    if (ImGui::SmallButton("+##map-zoom")) travelMapZoom_ = std::min(2.4f, travelMapZoom_ + 0.15f);
    ImGui::SameLine();
    if (ImGui::SmallButton("Fit##map-zoom")) travelMapZoom_ = 1.0f;
    ImGui::SameLine();
    ImGui::TextDisabled("Zoom %.0f%% | Ctrl+wheel zooms, middle-drag pans", travelMapZoom_ * 100.0f);

    const float cellPx = 38.0f * travelMapZoom_;
    const float width = static_cast<float>(app::GameSession::MapGridCols) * cellPx;
    const float height = static_cast<float>(app::GameSession::MapGridRows) * cellPx;
    const float viewportWidth = std::max(200.0f, ImGui::GetContentRegionAvail().x);
    const float viewportHeight = travelMapExpanded_
        ? std::max(360.0f, ImGui::GetContentRegionAvail().y - 170.0f) : 340.0f;

    ImGui::BeginChild("travel-map-viewport", ImVec2(viewportWidth, viewportHeight),
        ImGuiChildFlags_Borders,
        ImGuiWindowFlags_AlwaysVerticalScrollbar | ImGuiWindowFlags_HorizontalScrollbar);

    if (ImGui::IsWindowHovered() && ImGui::GetIO().KeyCtrl &&
        ImGui::GetIO().MouseWheel != 0.0f) {
        travelMapZoom_ = std::clamp(travelMapZoom_ + ImGui::GetIO().MouseWheel * 0.1f,
            0.6f, 2.4f);
    }
    if (ImGui::IsWindowHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        const ImVec2 delta = ImGui::GetIO().MouseDelta;
        ImGui::SetScrollX(ImGui::GetScrollX() - delta.x);
        ImGui::SetScrollY(ImGui::GetScrollY() - delta.y);
    }

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("travel-map", ImVec2(width, height));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 mapEnd(origin.x + width, origin.y + height);

    draw->AddRectFilled(origin, mapEnd, IM_COL32(16, 20, 20, 255), 8.0f);
    draw->AddCircleFilled(ImVec2((origin.x + mapEnd.x) * 0.5f, (origin.y + mapEnd.y) * 0.5f),
        width * 0.42f, IM_COL32(44, 52, 48, 22), 64);
    for (int gx = 1; gx < app::GameSession::MapGridCols; ++gx) {
        const float x = origin.x + width * static_cast<float>(gx) /
            static_cast<float>(app::GameSession::MapGridCols);
        draw->AddLine(ImVec2(x, origin.y), ImVec2(x, mapEnd.y), IM_COL32(70, 84, 78, 24), 1.0f);
    }
    for (int gy = 1; gy < app::GameSession::MapGridRows; ++gy) {
        const float y = origin.y + height * static_cast<float>(gy) /
            static_cast<float>(app::GameSession::MapGridRows);
        draw->AddLine(ImVec2(origin.x, y), ImVec2(mapEnd.x, y), IM_COL32(70, 84, 78, 24), 1.0f);
    }
    drawMapTerrain(draw, origin, width, height);
    drawCompassRose(draw, ImVec2(mapEnd.x - 44.0f, origin.y + 46.0f), 20.0f);

    const auto toScreen = [&origin, width, height](double nx, double ny) {
        return ImVec2(origin.x + static_cast<float>(nx) * width,
            origin.y + static_cast<float>(1.0 - ny) * height);
    };
    const auto findNode = [&nodes](const std::string& id)
            -> const app::GameSession::TravelMapNode* {
        for (const auto& node : nodes)
            if (node.id == id) return &node;
        return nullptr;
    };

    // Roads between towns as ink curves rather than grid elbows.
    for (const auto& town : session.data().towns()) {
        const auto* a = findNode(town.id);
        if (a == nullptr) continue;
        for (const auto& [otherId, hours] : town.travelHours) {
            (void)hours;
            if (town.id >= otherId) continue;
            const auto* b = findNode(otherId);
            if (b == nullptr) continue;
            const bool onJourney =
                (!state.roadSegmentFromTown.empty() &&
                 ((town.id == state.roadSegmentFromTown &&
                   otherId == state.roadSegmentToTown) ||
                  (town.id == state.roadSegmentToTown &&
                   otherId == state.roadSegmentFromTown)));
            const ImU32 color = onJourney ? IM_COL32(232, 184, 75, 255)
                : (b->tint == 1 || a->tint == 1) ? IM_COL32(90, 180, 110, 220)
                : (b->tint == 2 || a->tint == 2) ? IM_COL32(200, 90, 80, 220)
                : IM_COL32(120, 140, 130, 170);
            const ImVec2 pa = toScreen(a->x, a->y);
            const ImVec2 pb = toScreen(b->x, b->y);
            const ImVec2 direction(pb.x - pa.x, pb.y - pa.y);
            const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
            if (length <= 0.001f) continue;
            const ImVec2 normal(-direction.y / length, direction.x / length);
            const float bend = std::min(70.0f, length * 0.12f);
            const ImVec2 c1(pa.x + direction.x * 0.33f + normal.x * bend,
                pa.y + direction.y * 0.33f + normal.y * bend);
            const ImVec2 c2(pa.x + direction.x * 0.66f + normal.x * bend,
                pa.y + direction.y * 0.66f + normal.y * bend);
            draw->AddBezierCubic(pa, c1, c2, pb, IM_COL32(0, 0, 0, 90),
                onJourney ? 5.0f : 3.0f);
            draw->AddBezierCubic(pa, c1, c2, pb, color, onJourney ? 2.4f : 1.4f);
        }
    }

    // Nearby ground links.
    for (const auto& node : nodes) {
        if (node.kind == "town" || node.kind == "site") continue;
        if (!node.visible) continue;
        const auto* townNode = findNode(node.townId);
        if (townNode == nullptr) continue;
        dottedLine(draw, toScreen(townNode->x, townNode->y), toScreen(node.x, node.y),
            node.discovered ? IM_COL32(100, 150, 128, 150) : IM_COL32(80, 85, 80, 110), 9.0f, 1.1f);
    }

    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const app::GameSession::TravelMapNode* hovered = nullptr;
    float bestDistance = 1.0e9f;
    const double now = ImGui::GetTime();

    for (const auto& node : nodes) {
        if (!node.visible) continue;
        const ImVec2 pos = toScreen(node.x, node.y);
        const bool isTown = node.kind == "town";
        const float radius = isTown ? 13.0f : 8.0f;

        ImU32 fill = IM_COL32(150, 160, 150, 255);
        if (isTown) {
            fill = node.tint == 1 ? IM_COL32(90, 180, 110, 255)
                : node.tint == 2 ? IM_COL32(210, 90, 80, 255)
                : node.tint == 3 ? IM_COL32(220, 165, 70, 255)
                : IM_COL32(168, 186, 210, 255);
        } else if (node.kind == "site") {
            fill = IM_COL32(215, 175, 70, 255);
        } else if (!node.discovered) {
            fill = IM_COL32(110, 115, 110, 190);
        } else {
            fill = IM_COL32(120, 180, 150, 255);
        }

        if (node.current) {
            const float pulse = 3.0f + static_cast<float>(std::sin(now * 2.0)) * 2.0f;
            draw->AddCircle(pos, radius + 5.0f + pulse, IM_COL32(232, 184, 75, 220), 32, 1.5f);
        }
        if (node.id == selectedTravelNodeId_) {
            draw->AddRect(ImVec2(pos.x - radius - 5.0f, pos.y - radius - 5.0f),
                ImVec2(pos.x + radius + 5.0f, pos.y + radius + 5.0f),
                IM_COL32(232, 184, 75, 255), 3.0f, 0, 1.5f);
        }

        if (!node.discovered) {
            draw->AddCircle(pos, radius * 0.8f, fill, 16, 1.2f);
            draw->AddText(ImVec2(pos.x - 3.0f, pos.y - 7.0f), fill, "?");
        } else if (isTown) {
            drawTownGlyph(draw, pos, radius, fill);
        } else if (node.kind == "waystation") {
            drawWaystationGlyph(draw, pos, radius, fill);
        } else if (node.kind == "site") {
            drawSiteGlyph(draw, pos, radius, fill);
        } else {
            drawLocationGlyph(draw, pos, radius, fill);
        }

        const bool showLabel = isTown || (node.discovered && travelMapZoom_ >= 0.85f);
        if (showLabel) {
            const std::string label = node.current ? node.label + " (you)" : node.label;
            const ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
            const ImVec2 textPos(pos.x + radius + 5.0f, pos.y - textSize.y * 0.5f);
            draw->AddRectFilled(ImVec2(textPos.x - 3.0f, textPos.y - 1.0f),
                ImVec2(textPos.x + textSize.x + 3.0f, textPos.y + textSize.y + 1.0f),
                IM_COL32(10, 14, 14, 170), 3.0f);
            draw->AddText(textPos, isTown ? IM_COL32(235, 230, 215, 255)
                                        : IM_COL32(160, 165, 160, 220), label.c_str());
        }

        const float distance = std::hypot(mouse.x - pos.x, mouse.y - pos.y);
        if (distance < radius * 2.4f && distance < bestDistance) {
            bestDistance = distance;
            hovered = &node;
        }
    }

    if (state.transit.active) {
        const auto* fromNode = findNode(state.transit.fromId);
        const auto* toNode = findNode(state.transit.toId);
        if (fromNode != nullptr && toNode != nullptr && state.transit.totalMinutes > 0) {
            const float fraction = static_cast<float>(state.transit.traveledMinutes) /
                static_cast<float>(state.transit.totalMinutes);
            const ImVec2 from = toScreen(fromNode->x, fromNode->y);
            const ImVec2 to = toScreen(toNode->x, toNode->y);
            const ImVec2 here(from.x + (to.x - from.x) * fraction,
                from.y + (to.y - from.y) * fraction);
            dottedLine(draw, from, here, IM_COL32(232, 184, 75, 200), 6.0f, 1.4f);
            draw->AddCircleFilled(here, 6.0f, IM_COL32(232, 184, 75, 255));
            draw->AddCircle(here, 10.0f, IM_COL32(232, 184, 75, 180), 16, 1.4f);
            draw->AddText(ImVec2(here.x + 10.0f, here.y - 6.0f),
                IM_COL32(232, 184, 75, 255), "Wilderness");
        }
    }

    if (hovered != nullptr && ImGui::IsWindowHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(hovered->label.c_str());
        ImGui::TextDisabled("%s%s", hovered->kind.c_str(),
            hovered->current ? " | you are here" : "");
        if (hovered->kind == "town" && !hovered->current) {
            const auto quote = session.quoteTravelToTown(hovered->id);
            if (quote.valid)
                ImGui::TextDisabled("Road: %s",
                    formatDuration(quote.effectiveMinutes / 60.0).c_str());
        }
        const char* danger = hovered->tint == 1 ? "suppressed"
            : hovered->tint == 2 ? "bandit activity"
            : hovered->tint == 3 ? "beast sightings" : nullptr;
        if (danger != nullptr) ImGui::TextColored(tokens::Warning, "%s", danger);
        ImGui::EndTooltip();
    }

    if (clicked) {
        if (hovered != nullptr) selectedTravelNodeId_ = hovered->id;
        else selectedTravelNodeId_.clear();
    }

    // Legend.
    {
        const float legendY = mapEnd.y - 20.0f;
        float x = origin.x + 12.0f;
        const struct LegendEntry { ImU32 color; const char* label; } entries[] = {
            {IM_COL32(168, 186, 210, 255), "town"},
            {IM_COL32(120, 180, 150, 255), "ground"},
            {IM_COL32(232, 184, 75, 255), "you"},
            {IM_COL32(200, 90, 80, 255), "danger"},
        };
        for (const auto& entry : entries) {
            draw->AddCircleFilled(ImVec2(x + 4.0f, legendY + 7.0f), 3.5f, entry.color);
            draw->AddText(ImVec2(x + 12.0f, legendY), IM_COL32(170, 170, 155, 190),
                entry.label);
            x += 26.0f + ImGui::CalcTextSize(entry.label).x + 12.0f;
        }
    }

    const ImVec2 viewportPosition = ImGui::GetWindowPos();
    const ImVec2 viewportExtent = ImGui::GetWindowSize();
    ImGui::EndChild();

    // Inspector: the only place travel can be started.
    const app::GameSession::TravelMapNode* selected = nullptr;
    for (const auto& node : nodes) {
        if (node.id == selectedTravelNodeId_) {
            selected = &node;
            break;
        }
    }

    const auto drawInspector = [&]() {
        if (selected == nullptr) {
            ImGui::TextDisabled("Select a place on the map to inspect it.");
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
            return;
        }
        if (selected->kind == "town" || selected->kind == "location" ||
            selected->kind == "waystation") {
            const bool toTown = selected->kind == "town";
            const auto quote = toTown ? session.quoteTravelToTown(selected->id)
                : session.quoteTravelToLocation(selected->id);
            if (quote.valid) {
                ImGui::TextDisabled("Travel: %s",
                    formatDuration(quote.effectiveMinutes / 60.0).c_str());
                ImGui::TextDisabled(
                    "Base %s x weather %.2f x mount %.2f x movement %.2f x rope %.2f",
                    formatDuration(quote.baseMinutes / 60.0).c_str(),
                    quote.weatherMultiplier, quote.mountMultiplier,
                    quote.movementMultiplier, quote.ropeMultiplier);
                if (quote.movementArtBlocked)
                    ImGui::TextDisabled(
                        session.hasMount()
                            ? "Movement art inactive while mounted."
                            : "Insufficient Divine Sense - walking instead.");
                else if (quote.usesMovementArt && quote.divineSenseCost > 0.0)
                    ImGui::TextDisabled("Movement art Divine Sense cost: %.1f",
                        quote.divineSenseCost);
            }
        }
        const bool sameTown = selected->townId == state.currentTownId;
        const bool validKind = selected->kind == "town" || selected->kind == "location" ||
            selected->kind == "waystation" || selected->kind == "site";
        const bool enabled = !state.activity.active && validKind;
        const char* reason = nullptr;
        if (state.activity.active) reason = "Stop the current activity first.";
        else if (!validKind) reason = "This place cannot be entered from here.";
        else if (!sameTown && selected->kind != "town")
            reason = "Travel to that town before entering its wilds.";

        if (actionButton("Travel", ActionVariant::Primary, ImVec2(140.0f, 0.0f), enabled, reason)) {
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
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear selection")) selectedTravelNodeId_.clear();
    };

    if (travelMapExpanded_) {
        const float overlayWidth = std::min(viewportExtent.x - 40.0f,
            std::clamp(viewportExtent.x * 0.36f, 260.0f, 380.0f * uiScale()));
        ImGui::SetCursorScreenPos(ImVec2(
            viewportPosition.x + viewportExtent.x - overlayWidth - 10.0f,
            viewportPosition.y + 10.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, tokens::withAlpha(tokens::Ink900, 0.94f));
        ImGui::BeginChild("travel-map-inspector-overlay",
            ImVec2(overlayWidth, viewportExtent.y - 20.0f), ImGuiChildFlags_Borders,
            ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::TextUnformatted("Inspector");
        ImGui::SameLine();
        if (ImGui::SmallButton("Map only")) travelMapExpanded_ = false;
        ImGui::Separator();
        drawInspector();
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::SetCursorScreenPos(ImVec2(viewportPosition.x,
            viewportPosition.y + viewportExtent.y + ImGui::GetStyle().ItemSpacing.y));
    } else {
        ImGui::Separator();
        drawInspector();
    }
}
void WorldScreen::drawTravelTab(app::GameSession& session) {
    beginPanel("world-travel-panel", nullptr, ImVec2(0.0f, 0.0f), true);
    const auto& data = session.data();
    const auto& state = session.state();
    const auto templateEntry = std::find_if(data.worldTemplates().begin(), data.worldTemplates().end(),
        [&state](const auto& entry) { return entry.id == state.worldTemplateId; });
    drawTravelMap(session);
    if (templateEntry != data.worldTemplates().end()) {
        ImGui::Text("%s", templateEntry->name.c_str());
        ImGui::TextWrapped("%s", templateEntry->description.c_str());
        ImGui::TextDisabled("Settlements: %d | Races present: %d", templateEntry->settlementCount,
            static_cast<int>(templateEntry->raceIds.size()));
        ImGui::Separator();
    }
    if (state.transit.active) {
        const auto& transit = state.transit;
        std::string destinationName = transit.toId;
        if (const auto* town = session.towns().town(transit.toId))
            destinationName = town->name;
        else if (const auto* loc = data.location(transit.toId))
            destinationName = loc->name;
        const float fraction = transit.totalMinutes > 0
            ? static_cast<float>(transit.traveledMinutes) /
                static_cast<float>(transit.totalMinutes) : 0.0f;
        ImGui::TextColored(tokens::Gold500,
            "Wilderness — heading to %s", destinationName.c_str());
        ImGui::ProgressBar(std::clamp(fraction, 0.0f, 1.0f),
            ImVec2(-1.0f, 0.0f), "journey progress");
        const int remaining = std::max(0, transit.totalMinutes - transit.traveledMinutes);
        const double pace = session.transitRealSecondsPerGameMinute();
        const double realEta = pace > 0.0
            ? remaining * pace / std::max(0.1, session.worldClockSpeedMultiplier()) : 0.0;
        ImGui::TextDisabled("%s left on foot (~%.0fs of walking)", 
            formatDuration(remaining / 60.0).c_str(), realEta);
        ImGui::BeginDisabled(state.activity.active);
        if (ImGui::SmallButton("Camp")) {
            core::Command command;
            command.type = core::CommandType::CampTransit;
            session.setStatus(session.execute(command).message);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Forage")) {
            core::Command command;
            command.type = core::CommandType::ForageTransit;
            session.setStatus(session.execute(command).message);
        }
        ImGui::EndDisabled();
        disabledTooltip("Stop the current activity first.");
        ImGui::SameLine();
        if (ImGui::SmallButton("Turn back")) {
            core::Command command;
            command.type = core::CommandType::TurnBackTransit;
            session.setStatus(session.execute(command).message);
        }
        ImGui::Separator();
    }
    if (travelMapExpanded_) {
        endPanel();
        return;
    }
    const float travelAvailWidth = ImGui::GetContentRegionAvail().x;
    const bool travelWide = travelAvailWidth >= 900.0f;
    const float travelPanelWidth = travelWide
        ? (travelAvailWidth - ImGui::GetStyle().ItemSpacing.x) * 0.5f : travelAvailWidth;
    const float travelPanelHeight = travelWide ? 340.0f : 260.0f;
    ImGui::BeginChild("travel-cities-panel", ImVec2(travelPanelWidth, travelPanelHeight),
        ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    if (ImGui::CollapsingHeader("Distant Cities", ImGuiTreeNodeFlags_DefaultOpen)) {
    for (const auto& town : data.towns()) {
        ImGui::TextColored(town.id == state.currentTownId
                ? tokens::Success : tokens::Gold500,
            "%s", town.name.c_str());
        if (town.id == state.currentTownId) {
            ImGui::SameLine();
            ImGui::TextDisabled("(current town)");
        }
        const auto* tier = data.townTier(town.tierId);
        if (tier) {
            ImGui::TextDisabled("%s | population %d | spirit stones: %s", tier->name.c_str(),
                town.population, tier->spiritStoneAccess.c_str());
        }
        ImGui::TextWrapped("%s", town.description.c_str());
        if (town.id != state.currentTownId) {
            ImGui::BeginDisabled(state.activity.active);
            const auto quote = session.quoteTravelToTown(town.id);
            if (ImGui::Button(("Travel here (" +
                    formatDuration(quote.effectiveMinutes / 60.0) + ")##" + town.id).c_str())) {
                core::Command command;
                command.type = core::CommandType::TravelToTown;
                command.locationId = town.id;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::BeginTooltip();
                ImGui::TextDisabled(
                    "Base %s x weather %.2f x mount %.2f x movement %.2f",
                    formatDuration(quote.baseMinutes / 60.0).c_str(),
                    quote.weatherMultiplier, quote.mountMultiplier,
                    quote.movementMultiplier);
                if (quote.movementArtBlocked)
                    ImGui::TextDisabled(session.hasMount()
                        ? "Movement art inactive while mounted."
                        : "Insufficient Divine Sense - walking instead.");
                else if (quote.usesMovementArt && quote.divineSenseCost > 0.0)
                    ImGui::TextDisabled("Movement art Divine Sense cost: %.1f",
                        quote.divineSenseCost);
                ImGui::EndTooltip();
            }
            {
                const auto* hereTown = session.towns().town(state.currentTownId);
                if (hereTown != nullptr && hereTown->hasFormation && town.hasFormation) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(("Teleport##" + town.id).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::UseTeleportFormation;
                        command.locationId = town.id;
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                }
            }
            ImGui::EndDisabled();
            disabledTooltip("Stop the current activity first.");
            {
                const double roadHours = quote.effectiveMinutes / 60.0;
                const double endurance = session.needs().enduranceHours(session.character());
                const double drainPct = roadHours / std::max(1.0, endurance) * 100.0 *
                    session.needs().sleepDebtFatigueMultiplier(session.character());
                if (quote.baseMinutes > session.balance().town.longRoadMaxLegMinutes)
                    ImGui::TextDisabled("Walk it in stages between waystations (endurance ~%.0f h).",
                        endurance);
                else
                    ImGui::TextDisabled("Road fatigue: ~%.0f%% of your endurance.", drainPct);
            }
            if (state.activity.active) ImGui::SameLine();
            if (state.activity.active) ImGui::TextDisabled("Stop the current activity first.");
        }
        ImGui::Separator();
    }
    }
    ImGui::EndChild();
    if (travelWide) ImGui::SameLine();
    ImGui::BeginChild("travel-ground-panel", ImVec2(travelPanelWidth, travelPanelHeight),
        ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    if (ImGui::CollapsingHeader("Nearby Ground", ImGuiTreeNodeFlags_DefaultOpen)) {
    {
        ImGui::Text("Around %s", state.currentTownId.c_str());
        ImGui::TextDisabled("Outdoor places carry their own ambient Qi; elemental "
            "places aid matching methods and affinities.");
        const auto* here = session.playerLocation();
        for (const auto& location : data.locations()) {
            if (location.townId != state.currentTownId) continue;
            ImGui::PushID(location.id.c_str());
            ImGui::Text("%s - %s (ambient %.2f)", location.name.c_str(),
                location.kind.c_str(), location.ambientQi);
            if (!location.elementalLean.empty()) {
                std::string lean;
                for (const auto& [elementId, weight] : location.elementalLean) {
                    const auto* element = data.element(elementId);
                    if (!lean.empty()) lean += ", ";
                    lean += (element ? element->name : elementId) + " " +
                        std::to_string(weight);
                }
                ImGui::TextDisabled("Leans: %s", lean.c_str());
            }
            {
                const auto& region = session.worldRegion();
                for (const auto& cell : region.cells) {
                    if (cell.locationId != location.id) continue;
                    if (!cell.hazards.empty()) {
                        std::string warnings;
                        for (const auto& hazard : cell.hazards) {
                            if (!warnings.empty()) warnings += ", ";
                            warnings += hazard.id;
                        }
                        ImGui::TextColored(tokens::Cinnabar,
                            "Destination cell hazardous: %s", warnings.c_str());
                    }
                    break;
                }
            }
            const bool isHere = here && here->id == location.id;
            ImGui::BeginDisabled(state.activity.active || isHere);
            const auto locationQuote = isHere
                ? app::GameSession::TravelQuote{}
                : session.quoteTravelToLocation(location.id);
            if (ImGui::Button(isHere ? "You are here"
                    : ("Travel here (" + formatDuration(
                          locationQuote.effectiveMinutes / 60.0) +
                        ")")
                          .c_str())) {
                core::Command command;
                command.type = core::CommandType::TravelToLocation;
                command.targetId = location.id;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::EndDisabled();
            if (!isHere && ImGui::IsItemHovered()) {
                ImGui::BeginTooltip();
                ImGui::TextDisabled(
                    "Base %s x weather %.2f x mount %.2f x movement %.2f x rope %.2f",
                    formatDuration(locationQuote.baseMinutes / 60.0).c_str(),
                    locationQuote.weatherMultiplier, locationQuote.mountMultiplier,
                    locationQuote.movementMultiplier, locationQuote.ropeMultiplier);
                if (locationQuote.movementArtBlocked)
                    ImGui::TextDisabled(session.hasMount()
                        ? "Movement art inactive while mounted."
                        : "Insufficient Divine Sense - walking instead.");
                ImGui::EndTooltip();
            }
            disabledTooltip("You are already here or busy with another activity.");
            if (isHere) {
                ImGui::TextDisabled("Resources, roaming actors and lairs are "
                    "interacted with on the wilderness map, not through menu buttons.");
                ImGui::BeginDisabled(state.activity.active);
                if (ImGui::Button(("Scan with Divine Sense##routes-scan-" + location.id).c_str())) {
                    std::string scanMessage;
                    session.divineSenseScan(scanMessage);
                    session.setStatus(scanMessage);
                }
                ImGui::EndDisabled();
                disabledTooltip("Stop the current activity first.");
                if (ImGui::CollapsingHeader(("Recipe search & substitutions##cook-" +
                        location.id).c_str())) {
                    drawRecipePanel(session, recipePanelState_, "world");
                }
                for (const auto& recipe : session.data().cookingRecipes()) {
                    if (!systems::IngredientPool::hasCookingIngredients(
                            session.character().inventory, session.items(), recipe))
                        continue;
                    if (ImGui::Button(("Cook " + recipe.name + " (" +
                            formatDuration(recipe.minutes / 60.0) + ")##cook" +
                            recipe.id).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::CookRecipe;
                        command.targetId = recipe.id;
                        session.setStatus(session.execute(command).message);
                    }
                    ImGui::SameLine();
                }
                if (location.kind == "forest" || location.kind == "fields" ||
                    location.kind == "riverbank") {
                    for (const char* trapItem : {"snare_trap", "sturdy_snare"}) {
                        if (!session.character().inventory.stackFor(trapItem)) continue;
                        if (ImGui::Button(("Place trap##" + location.id + trapItem).c_str())) {
                            core::Command command;
                            command.type = core::CommandType::PlaceTrap;
                            command.targetId = trapItem;
                            session.setStatus(session.execute(command).message);
                        }
                        ImGui::SameLine();
                    }
                    for (const auto& trap : state.placedTraps) {
                        if (trap.locationId != location.id) continue;
                        if (ImGui::Button(("Take up trap##" + location.id +
                                std::to_string(trap.placedDay)).c_str())) {
                            core::Command command;
                            command.type = core::CommandType::RemoveTrap;
                            command.targetId = location.id;
                            session.setStatus(session.execute(command).message);
                        }
                        ImGui::SameLine();
                    }
                }
                if (location.kind == "road") {
                    if (ImGui::Button(("Wait on the road 1h##" + location.id).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::RoadWait;
                        command.amount = 1.0;
                        session.setStatus(session.execute(command).message);
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(("Wait 4h##" + location.id).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::RoadWait;
                        command.amount = 4.0;
                        session.setStatus(session.execute(command).message);
                    }
                    ImGui::SameLine();
                    for (const auto& [label, kindId] : std::vector<std::pair<const char*, const char*>>{
                             {"Ambush traveler", "traveler"},
                             {"Ambush caravan", "merchant"},
                             {"Ambush patrol", "patrol"}}) {
                        if (ImGui::Button((std::string(label) + "##" + location.id).c_str())) {
                            core::Command command;
                            command.type = core::CommandType::RoadAmbush;
                            command.targetId = kindId;
                            session.setStatus(session.execute(command).message);
                        }
                        ImGui::SameLine();
                    }
                }
                if (location.kind == "waystation") {
                    if (ImGui::Button(("Rest at the inn (15 gold)##" + location.id).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::RestAtWaystation;
                        session.setStatus(session.execute(command).message);
                    }
                    ImGui::SameLine();
                    for (const auto& [itemId, price] : std::vector<std::pair<const char*, int>>{
                             {"travel_ration", 5}, {"healing_pill", 15}, {"qi_pill", 25}}) {
                        if (ImGui::Button(("Buy " + std::string(itemId) + " (" +
                                std::to_string(price) + "g)##" + location.id).c_str())) {
                            core::Command command;
                            command.type = core::CommandType::BuyWaystationSupply;
                            command.targetId = itemId;
                            session.setStatus(session.execute(command).message);
                        }
                        ImGui::SameLine();
                    }
                    if (session.hasMount() &&
                        ImGui::Button(("Stable horse (8 gold)##" + location.id).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::StableMount;
                        session.setStatus(session.execute(command).message);
                    }
                    ImGui::SameLine();
                }
                if (ImGui::Button(("Train body (2h)##" + location.id).c_str())) {
                    core::Command command;
                    command.type = core::CommandType::BeginActivity;
                    command.activityKind = core::ActivityKind::Activity;
                    command.targetId = "physical_training";
                    command.locationId = location.id;
                    command.amount = 2.0;
                    session.setStatus(session.execute(command).message);
                }
                ImGui::SameLine();
                if (ImGui::Button(("Meditate (2h)##" + location.id).c_str())) {
                    core::Command command;
                    command.type = core::CommandType::BeginActivity;
                    command.activityKind = core::ActivityKind::Meditation;
                    command.locationId = location.id;
                    command.amount = 2.0;
                    session.setStatus(session.execute(command).message);
                }
                ImGui::SameLine();
                {
                    const auto leaveQuote = session.quoteLeaveLocation();
                    if (ImGui::Button(("Return to town (" +
                            formatDuration(leaveQuote.effectiveMinutes / 60.0) +
                            ")##" + location.id).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::LeaveLocation;
                        session.setStatus(session.execute(command).message);
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::BeginTooltip();
                        ImGui::TextDisabled(
                            "Base %s x weather %.2f x mount %.2f x movement %.2f x rope %.2f",
                            formatDuration(leaveQuote.baseMinutes / 60.0).c_str(),
                            leaveQuote.weatherMultiplier, leaveQuote.mountMultiplier,
                            leaveQuote.movementMultiplier, leaveQuote.ropeMultiplier);
                        if (leaveQuote.movementArtBlocked)
                            ImGui::TextDisabled(session.hasMount()
                                ? "Movement art inactive while mounted."
                                : "Insufficient Divine Sense - walking instead.");
                        else if (leaveQuote.usesMovementArt && leaveQuote.divineSenseCost > 0.0)
                            ImGui::TextDisabled("Movement art Divine Sense cost: %.1f",
                                leaveQuote.divineSenseCost);
                        const auto* hereCell = session.currentWorldCell();
                        if (hereCell != nullptr && !hereCell->hazards.empty())
                            ImGui::TextColored(tokens::Cinnabar,
                                "Origin cell is hazardous (%s).",
                                hereCell->primaryHazard().c_str());
                        ImGui::EndTooltip();
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Camp here (sleep outside, 1/3 recovery)")) {
                    core::Command command;
                    command.type = core::CommandType::BeginActivity;
                    command.activityKind = core::ActivityKind::Sleep;
                    command.locationId = location.id;
                    command.amount = 8.0;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
            }
            ImGui::PopID();
            ImGui::Separator();
        }
    }
    }
    ImGui::EndChild();
    drawHiddenSites(session);
    endPanel();
}

void WorldScreen::drawSiteExploration(app::GameSession& session) {
    const auto& state = session.state();
    // Active exploration run.
    if (!state.activeSiteId.empty()) {
        const auto siteIt = std::find_if(state.discoveredSites.begin(),
            state.discoveredSites.end(),
            [&state](const core::DiscoveredSiteState& entry) {
                return entry.instanceId == state.activeSiteId;
            });
        if (siteIt != state.discoveredSites.end()) {
            const auto* site = &*siteIt;
            const auto* tmpl = session.data().hiddenSite(site->templateId);
            ImGui::Separator();
            ImGui::Text("Exploring: %s (chamber %d of %d)%s",
                tmpl ? tmpl->name.c_str() : site->templateId.c_str(),
                state.activeRoomIndex + 1, static_cast<int>(site->rooms.size()),
                site->ancient ? " — ancient and empty" : "");
            const auto& room = site->rooms[static_cast<std::size_t>(
                std::clamp(state.activeRoomIndex, 0,
                    static_cast<int>(site->rooms.size()) - 1))];
            const char* roomText = "An empty chamber.";
            if (room.kind == "enemy") roomText = "Something lives in this chamber.";
            else if (room.kind == "guardian") roomText = "A guardian blocks the way.";
            else if (room.kind == "chest") roomText = "A chest waits here.";
            else if (room.kind == "shrine") roomText = "A quiet shrine hums faintly.";
            else if (room.kind == "lore") roomText = "Inscriptions cover the walls.";
            else if (room.kind == "trap") roomText = "The floor looks too even here.";
            else if (room.kind == "puzzle") roomText = "A sealed cache bears shifting marks.";
            ImGui::TextWrapped("%s%s", roomText, room.cleared ? " (dealt with)" : "");
            const auto siteAction = [&session](const char* action, const char* label) {
                if (ImGui::Button(label)) {
                    core::Command command;
                    command.type = core::CommandType::SiteRoomAction;
                    command.targetId = action;
                    session.setStatus(session.execute(command).message);
                    return true;
                }
                return false;
            };
            if (!room.cleared) {
                if (room.kind == "enemy" || room.kind == "guardian")
                    siteAction("fight", "Fight");
                else if (room.kind == "chest") {
                    if (room.lockLevel > 0) {
                        ImGui::TextDisabled("Locked (level %d)", room.lockLevel);
                        siteAction("force", "Force lock");
                        ImGui::SameLine();
                        siteAction("blast", "Blast with Qi");
                        ImGui::SameLine();
                        siteAction("silent", "Slip silently");
                    } else {
                        siteAction("open", "Open chest");
                    }
                }
                else if (room.kind == "lore")
                    siteAction("read", "Read inscriptions");
                else if (room.kind == "shrine")
                    siteAction("rest", "Rest at shrine (2h)");
                else if (room.kind == "trap")
                    siteAction("open", "Disarm the trap");
                else if (room.kind == "puzzle")
                    siteAction("open", "Study the seal");
            } else if (state.activeRoomIndex < static_cast<int>(site->rooms.size()) - 1) {
                ImGui::SameLine();
                if (ImGui::Button("Go deeper")) {
                    core::Command command;
                    command.type = core::CommandType::SiteDeeper;
                    session.setStatus(session.execute(command).message);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Retreat")) {
                core::Command command;
                command.type = core::CommandType::RetreatSite;
                session.setStatus(session.execute(command).message);
            }
        }
    }
}

void WorldScreen::drawHiddenSites(app::GameSession& session) {
    const auto& state = session.state();
    ImGui::Separator();
    ImGui::Text("Hidden sites");
    ImGui::TextDisabled("Found by treasure maps, searching the wilds, or a watchful eye on the road.");
    if (session.playerLocation()) {
        if (ImGui::Button("Search for hidden sites (2h)")) {
            core::Command command;
            command.type = core::CommandType::DiscoverSiteBySearch;
            session.setStatus(session.execute(command).message);
        }
        ImGui::SameLine();
    }
    for (const char* mapId : {"treasure_map", "star_chart_map"}) {
        if (!session.character().inventory.stackFor(mapId)) continue;
        const auto defIt = session.items().items().find(mapId);
        if (defIt == session.items().items().end()) continue;
        if (ImGui::Button(("Use " + defIt->second.name + "##map" + mapId).c_str())) {
            core::Command command;
            command.type = core::CommandType::UseTreasureMap;
            command.targetId = mapId;
            session.setStatus(session.execute(command).message);
        }
        ImGui::SameLine();
    }
    drawSiteExploration(session);
    for (const auto& site : state.discoveredSites) {
        if (site.townId != state.currentTownId) continue;
        const auto* tmpl = session.data().hiddenSite(site.templateId);
        ImGui::PushID(site.instanceId.c_str());
        const bool cleared = site.clearedDay >= 0 && tmpl &&
            state.world.day < site.clearedDay + tmpl->respawnDays;
        ImGui::Text("%s — near %s%s%s", tmpl ? tmpl->name.c_str() : site.templateId.c_str(),
            site.parentId.c_str(), site.ancient ? " (ancient, empty)" : "",
            cleared ? " (cleared)" : "");
        ImGui::BeginDisabled(state.activity.active || cleared);
        if (ImGui::Button("Enter")) {
            core::Command command;
            command.type = core::CommandType::EnterHiddenSite;
            command.targetId = site.instanceId;
            session.setStatus(session.execute(command).message);
        }
        ImGui::EndDisabled();
        disabledTooltip("The site is cleared or you are busy with another activity.");
        ImGui::PopID();
        ImGui::Separator();
    }
}

void WorldScreen::drawJournalTab(app::GameSession& session) {
    beginPanel("world-journal-panel", nullptr, ImVec2(0.0f, 0.0f), true);
    const auto& state = session.state();
    const auto& data = session.data();

    sectionHeader("Active");
    bool anyActive = false;
    for (const auto& definition : data.quests()) {
        const auto found = state.quests.find(definition.id);
        if (found == state.quests.end() || found->second.stage != 1) continue;
        anyActive = true;
        ImGui::PushID(definition.id.c_str());
        ImGui::TextColored(tokens::Success, "%s", definition.name.c_str());
        ImGui::TextWrapped("%s", definition.description.c_str());
        for (std::size_t i = 0; i < definition.objectives.size(); ++i) {
            const auto& objective = definition.objectives[i];
            int have = 0;
            std::string label;
            if (objective.type == "activity") {
                const auto* activity = findActivity(data, objective.activityId);
                label = "Work: " + std::string(activity ? activity->name : objective.activityId);
                const auto p = found->second.progress.find(static_cast<int>(i));
                have = p == found->second.progress.end() ? 0 : p->second;
            } else if (objective.type == "gather_item" || objective.type == "deliver_item") {
                const auto* stack = session.character().inventory.stackFor(objective.itemId);
                have = stack ? stack->quantity : 0;
                label = std::string(objective.type == "deliver_item" ? "Deliver: " : "Gather: ") +
                    objective.itemId;
            } else if (objective.type == "travel") {
                label = "Travel to: " + objective.townId;
                const auto p = found->second.progress.find(static_cast<int>(i));
                have = p == found->second.progress.end() ? 0 : p->second;
            } else if (objective.type == "tournament_win") {
                label = "Win a tournament";
                const auto p = found->second.progress.find(static_cast<int>(i));
                have = p == found->second.progress.end() ? 0 : p->second;
            } else if (objective.type == "reach_realm") {
                label = "Reach realm: " + objective.townId;
                const auto p = found->second.progress.find(static_cast<int>(i));
                have = p == found->second.progress.end() ? 0 : p->second;
            }
            ImGui::Text("%s (%d/%d)", label.c_str(), have, objective.count);
            const float progress = objective.count > 0
                ? std::clamp(static_cast<float>(have) / static_cast<float>(objective.count),
                    0.0f, 1.0f)
                : 0.0f;
            ImGui::ProgressBar(progress, ImVec2(-1.0f, 6.0f), "");
        }
        const bool ready = session.quests().objectivesMet(state, definition);
        if (actionButton("Turn in", ActionVariant::Primary, ImVec2(140.0f, 0.0f), ready,
                ready ? nullptr : "Objectives are not complete.")) {
            core::Command command;
            command.type = core::CommandType::TurnInQuest;
            command.targetId = definition.id;
            session.setStatus(session.execute(command).message);
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    if (!anyActive) ImGui::TextDisabled("No active quests. Givers in this town are listed below.");

    sectionHeader("Town quest board");
    if (!state.currentTownId.empty()) {
        session.quests().ensureBoard(session.state(), state.currentTownId);
        const auto board = state.questBoards.find(state.currentTownId);
        bool anyOffer = false;
        if (board != state.questBoards.end()) {
            for (const auto& offer : board->second.offers) {
                if (offer.accepted) continue;
                if (state.world.day > offer.expiresDay) continue;
                const auto* tmpl = data.questTemplate(offer.templateId);
                if (tmpl == nullptr) continue;
                anyOffer = true;
                ImGui::PushID(offer.id.c_str());
                ImGui::TextColored(tokens::Gold500, "%s", tmpl->name.c_str());
                ImGui::TextWrapped("%s", tmpl->description.c_str());
                ImGui::TextDisabled("Reward: %d gold, %d favor%s | expires day %lld (%lld day(s) left)",
                    tmpl->gold, tmpl->favor,
                    tmpl->kitId.empty() ? "" : (" + kit " + tmpl->kitId).c_str(),
                    offer.expiresDay, std::max(0LL, offer.expiresDay - state.world.day));
                if (!tmpl->chainNextTemplateId.empty() || tmpl->expiryFavorPenalty > 0) {
                    std::string consequence;
                    if (!tmpl->chainNextTemplateId.empty())
                        consequence += "Leads to a follow-up task. ";
                    if (tmpl->expiryFavorPenalty > 0)
                        consequence += "Expiry costs " +
                            std::to_string(tmpl->expiryFavorPenalty) + " favor.";
                    ImGui::TextColored(tokens::Warning, "%s", consequence.c_str());
                }
                if (actionButton("Accept board task", ActionVariant::Primary,
                        ImVec2(160.0f, 0.0f), true,
                        nullptr)) {
                    core::Command command;
                    command.type = core::CommandType::AcceptQuest;
                    command.targetId = "board:" + state.currentTownId + ":" + offer.id;
                    session.setStatus(session.execute(command).message);
                }
                ImGui::Separator();
                ImGui::PopID();
            }
        }
        if (!anyOffer)
            ImGui::TextDisabled("No open board offers in this town. New tasks rotate daily.");
    }

    sectionHeader("Local work in progress");
    bool anyDynamic = false;
    for (const auto& [instanceId, quest] : state.dynamicQuests) {
        if (quest.stage != 1) continue;
        anyDynamic = true;
        ImGui::PushID(instanceId.c_str());
        ImGui::TextColored(tokens::Success, "%s", quest.name.c_str());
        if (quest.townId != state.currentTownId)
            ImGui::TextDisabled("Elsewhere: %s", quest.townId.c_str());
        ImGui::TextWrapped("%s", quest.description.c_str());
        const int have = quest.objectiveType == "gather_item" ||
                quest.objectiveType == "deliver_item"
            ? [&] {
                const auto* stack = session.character().inventory.stackFor(quest.targetId);
                return stack ? stack->quantity : 0;
            }()
            : quest.progress;
        ImGui::Text("Objective: %s %s (%d/%d) | expires day %lld (%lld day(s) left)",
            quest.objectiveType.c_str(), quest.targetId.c_str(), have, quest.requiredCount,
            quest.expiresDay, std::max(0LL, quest.expiresDay - state.world.day));
        if (!quest.chainNextTemplateId.empty())
            ImGui::TextDisabled("Follow-up chain expected after completion.");
        if (quest.expiryFavorPenalty > 0)
            ImGui::TextColored(tokens::Warning, "If it expires: -%d favor.",
                quest.expiryFavorPenalty);
        const bool ready = session.quests().objectivesMetDynamic(state, quest);
        if (actionButton("Turn in local work", ActionVariant::Primary, ImVec2(170.0f, 0.0f),
                ready, ready ? nullptr : "Objectives are not complete yet.")) {
            core::Command command;
            command.type = core::CommandType::TurnInQuest;
            command.targetId = "dynamic:" + instanceId;
            session.setStatus(session.execute(command).message);
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    if (!anyDynamic) ImGui::TextDisabled("No accepted local board/chain work is active.");

    sectionHeader("Available here");
    bool anyAvailable = false;
    for (const auto& definition : data.quests()) {
        if (state.quests.contains(definition.id)) continue;
        const bool giverHere = std::any_of(state.world.npcs.begin(), state.world.npcs.end(),
            [&definition, &state](const core::Npc& npc) {
                return npc.persistentId == definition.giverNpcId && npc.alive &&
                    npc.settlementId == state.currentTownId;
            });
        if (!giverHere) continue;
        anyAvailable = true;
        std::string reason;
        const bool open = session.quests().prerequisitesMet(state, definition, reason);
        ImGui::PushID(("available-" + definition.id).c_str());
        ImGui::TextColored(tokens::Gold500, "%s", definition.name.c_str());
        ImGui::TextWrapped("%s", definition.description.c_str());
        if (actionButton("Accept", ActionVariant::Primary, ImVec2(120.0f, 0.0f), open,
                open ? nullptr : reason.c_str())) {
            core::Command command;
            command.type = core::CommandType::AcceptQuest;
            command.targetId = definition.id;
            session.setStatus(session.execute(command).message);
        }
        if (!open) ImGui::TextDisabled("%s", reason.c_str());
        ImGui::Separator();
        ImGui::PopID();
    }
    if (!anyAvailable) ImGui::TextDisabled("No quest givers are in this town right now.");

    sectionHeader("Completed");
    bool anyCompleted = false;
    for (const auto& [questId, questState] : state.quests) {
        if (questState.stage != 2) continue;
        anyCompleted = true;
        const auto* definition = data.quest(questId);
        ImGui::BulletText("%s", definition ? definition->name.c_str() : questId.c_str());
    }
    if (!anyCompleted) ImGui::TextDisabled("Nothing completed yet.");

    sectionHeader("Letters");
    {
        static int letterNpcIndex = 0;
        static int letterTopicIndex = 0;
        static const char* letterTopics[] = {"greeting", "news", "favor", "business"};
        std::vector<const core::Npc*> correspondents;
        for (const auto& npc : state.world.npcs)
            if (npc.alive) correspondents.push_back(&npc);
        if (correspondents.empty()) {
            ImGui::TextDisabled("There is no one to write to.");
        } else {
            letterNpcIndex = std::clamp(letterNpcIndex, 0,
                static_cast<int>(correspondents.size()) - 1);
            std::vector<const char*> names;
            for (const auto* npc : correspondents) names.push_back(npc->character.name.c_str());
            ImGui::SetNextItemWidth(220.0f);
            ImGui::Combo("##letter-npc", &letterNpcIndex, names.data(),
                static_cast<int>(names.size()));
            ImGui::SameLine();
            ImGui::SetNextItemWidth(130.0f);
            ImGui::Combo("##letter-topic", &letterTopicIndex, letterTopics,
                IM_ARRAYSIZE(letterTopics));
            ImGui::SameLine();
            if (ImGui::Button("Send letter")) {
                std::string message;
                session.sendLetter(
                    correspondents[static_cast<std::size_t>(letterNpcIndex)]->persistentId,
                    letterTopics[letterTopicIndex], message);
                session.setStatus(message);
            }
        }
        int unread = 0;
        for (std::size_t index = 0; index < state.letters.size(); ++index) {
            const auto& letter = state.letters[index];
            if (!letter.delivered) {
                ImGui::TextDisabled("To %s: awaiting reply (day %lld).",
                    letter.npcName.c_str(), letter.deliverDay);
                continue;
            }
            if (!letter.read) ++unread;
            ImGui::PushID(letter.id.c_str());
            if (ImGui::CollapsingHeader(("Reply from " + letter.npcName).c_str())) {
                session.state().letters[index].read = true;
                ImGui::TextWrapped("%s", letter.reply.c_str());
                if (!letter.attachmentItemId.empty() && !letter.attachmentClaimed) {
                    const auto itemIt = session.items().items().find(
                        letter.attachmentItemId);
                    const std::string itemName = itemIt == session.items().items().end()
                        ? letter.attachmentItemId : itemIt->second.name;
                    ImGui::TextColored(tokens::Gold300, "Enclosed: %s x%d",
                        itemName.c_str(), letter.attachmentQuantity);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Take enclosure")) {
                        core::Command command;
                        command.type = core::CommandType::ClaimLetterEnclosure;
                        command.targetId = letter.id;
                        session.setStatus(session.execute(command).message);
                    }
                }
            }
            ImGui::PopID();
        }
        if (state.letters.empty())
            ImGui::TextDisabled("No letters yet.");
        else if (unread > 0)
            ImGui::TextColored(tokens::Gold500, "%d unread repl(ies).", unread);
    }
    endPanel();
}

void WorldScreen::drawOrganizationsTab(app::GameSession& session) {
    beginPanel("world-organizations-panel", nullptr, ImVec2(0.0f, 0.0f), true);
    const auto& state = session.state();
    const auto& data = session.data();
    const auto& character = session.character();
    const auto& organizations = data.organizations();
    if (organizations.empty()) {
        emptyState("No organizations are defined.");
        endPanel();
        return;
    }
    if (selectedOrganizationId_.empty())
        selectedOrganizationId_ = organizations.front().id;

    const float paneHeight = std::max(240.0f, ImGui::GetContentRegionAvail().y);
    if (ImGui::BeginTable("##org-layout", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Organizations", ImGuiTableColumnFlags_WidthFixed,
            260.0f * uiScale());
        ImGui::TableSetupColumn("Detail", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();

        ImGui::BeginChild("##org-list", ImVec2(0.0f, paneHeight), ImGuiChildFlags_Borders,
            ImGuiWindowFlags_AlwaysVerticalScrollbar);
        for (const auto& organization : organizations) {
            const bool member = std::any_of(character.society.memberships.begin(),
                character.society.memberships.end(), [&organization](const auto& entry) {
                    return entry.organizationId == organization.id;
                });
            if (member) ImGui::PushStyleColor(ImGuiCol_Text, tokens::Gold300);
            if (ImGui::Selectable(organization.name.c_str(),
                    organization.id == selectedOrganizationId_))
                selectedOrganizationId_ = organization.id;
            if (member) ImGui::PopStyleColor();
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", organization.description.c_str());
        }
        ImGui::EndChild();

        ImGui::TableNextColumn();
        ImGui::BeginChild("##org-detail", ImVec2(0.0f, paneHeight), ImGuiChildFlags_Borders,
            ImGuiWindowFlags_AlwaysVerticalScrollbar);
        const auto selected = std::find_if(organizations.begin(), organizations.end(),
            [this](const auto& organization) {
                return organization.id == selectedOrganizationId_;
            });
        if (selected == organizations.end()) {
            emptyState("Select an organization.");
        } else {
            const auto& organization = *selected;
            ImGui::PushFont(fonts::loaded().heading, ImGui::GetStyle().FontSizeBase * 1.40f);
            ImGui::TextColored(tokens::Gold500, "%s", organization.name.c_str());
            ImGui::PopFont();
            ImGui::TextWrapped("%s", organization.description.c_str());

            const auto membership = std::find_if(character.society.memberships.begin(),
                character.society.memberships.end(),
                [&organization](const auto& entry) {
                    return entry.organizationId == organization.id;
                });
            const bool isMember = membership != character.society.memberships.end();
            const int currentRank = isMember
                ? systems::OrganizationSystem::rankIndex(organization, membership->rankId)
                : -1;
            const registry::RankDefinition* nextRank = nullptr;
            if (nextRank == nullptr && currentRank + 1 <
                    static_cast<int>(organization.ranks.size()))
                nextRank = &organization.ranks[static_cast<std::size_t>(currentRank + 1)];
            if (!isMember && !organization.ranks.empty())
                nextRank = &organization.ranks.front();

            if (ImGui::BeginTabBar("##org-tabs")) {
                if (ImGui::BeginTabItem("Overview")) {
                    if (isMember) {
                        const auto* rank = systems::OrganizationSystem::findRank(
                            organization, membership->rankId);
                        ImGui::TextColored(tokens::Gold300, "You are a %s.",
                            rank != nullptr ? rank->name.c_str() : membership->rankId.c_str());
                        ImGui::TextDisabled("Service %.1f | Reputation %.1f | Contribution %.1f | Loyalty %.1f%s",
                            membership->service, membership->reputation,
                            membership->contribution, membership->loyalty,
                            membership->affiliationConcealed ? " | concealed" : "");
                        if (membership->rivalHeat > 0.0)
                            ImGui::TextColored(tokens::Warning, "Rival scrutiny: %.0f%%",
                                membership->rivalHeat);
                        if (membership->affiliationExposed)
                            ImGui::TextColored(tokens::Cinnabar,
                                "Your affiliation is exposed to rivals.");
                        if (actionButton(membership->affiliationConcealed
                                ? "Acknowledge openly" : "Conceal affiliation")) {
                            core::Command command;
                            command.type = core::CommandType::ToggleAffiliationConcealment;
                            command.targetId = organization.id;
                            session.setStatus(session.execute(command).message);
                        }
                    } else {
                        ImGui::TextDisabled(organization.invitationOnly
                            ? "Invitation-only. Earn the trust of the named contact."
                            : "Open to applicants.");
                        if (!organization.inviteNpcId.empty()) {
                            const auto* contact = findNpc(state, organization.inviteNpcId);
                            ImGui::TextDisabled("Contact: %s",
                                contact ? contact->character.name.c_str()
                                        : organization.inviteNpcId.c_str());
                        }
                        if (actionButton("Apply for membership")) {
                            core::Command command;
                            command.type = core::CommandType::ApplyOrganization;
                            command.targetId = organization.id;
                            session.setStatus(session.execute(command).message);
                        }
                    }
                    if (nextRank != nullptr) {
                        ImGui::Separator();
                        sectionHeader("Next rank");
                        ImGui::Text("%s", nextRank->name.c_str());
                        const auto line = [](const char* label, double have, double need) {
                            const bool ok = have >= need;
                            ImGui::TextColored(ok ? tokens::Success : tokens::Warning,
                                "%s %s (%.1f / %.1f)", ok ? "[x]" : "[ ]", label, have, need);
                        };
                        if (isMember) {
                            line("Contribution", membership->contribution,
                                nextRank->minimumContribution);
                            line("Service", membership->service, nextRank->minimumService);
                            line("Reputation", membership->reputation,
                                nextRank->minimumReputation);
                            line("Loyalty", membership->loyalty, nextRank->minimumLoyalty);
                            for (const auto& taskId : nextRank->promotionTaskIds) {
                                const bool done = std::find(
                                    membership->promotionCompletedTaskIds.begin(),
                                    membership->promotionCompletedTaskIds.end(), taskId) !=
                                    membership->promotionCompletedTaskIds.end();
                                ImGui::TextColored(done ? tokens::Success : tokens::Warning,
                                    "%s Trial: %s", done ? "[x]" : "[ ]", taskId.c_str());
                            }
                        } else {
                            ImGui::TextDisabled("Join first to begin the rank track.");
                        }
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Tasks")) {
                    const auto postingsIt = state.organizationTaskPostings.find(
                        organization.id);
                    std::vector<const registry::OrganizationTaskDefinition*> visibleTasks;
                    for (const auto& task : organization.tasks) {
                        const bool posted = postingsIt == state.organizationTaskPostings.end() ||
                            postingsIt->second.empty() ||
                            std::find(postingsIt->second.begin(), postingsIt->second.end(),
                                task.id) != postingsIt->second.end();
                        const bool trial = task.promotionOnly || (isMember &&
                            std::find(membership->promotionTaskIds.begin(),
                                membership->promotionTaskIds.end(), task.id) !=
                                membership->promotionTaskIds.end());
                        if (posted || trial) visibleTasks.push_back(&task);
                    }
                    if (visibleTasks.empty()) {
                        ImGui::TextDisabled(
                            "No tasks are posted for your rank today. Check back after the board rotates.");
                    } else if (ImGui::BeginTable("##org-tasks", 6,
                            ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                                ImGuiTableFlags_SizingStretchProp)) {
                        ImGui::TableSetupColumn("Task");
                        ImGui::TableSetupColumn("Hours", ImGuiTableColumnFlags_WidthFixed, 48.0f);
                        ImGui::TableSetupColumn("Service", ImGuiTableColumnFlags_WidthFixed, 64.0f);
                        ImGui::TableSetupColumn("Rep", ImGuiTableColumnFlags_WidthFixed, 48.0f);
                        ImGui::TableSetupColumn("Contrib", ImGuiTableColumnFlags_WidthFixed, 64.0f);
                        ImGui::TableSetupColumn("##start", ImGuiTableColumnFlags_WidthFixed, 80.0f);
                        ImGui::TableHeadersRow();
                        for (const auto* taskPtr : visibleTasks) {
                            const auto& task = *taskPtr;
                            ImGui::TableNextRow();
                            ImGui::TableNextColumn();
                            ImGui::TextUnformatted(task.name.c_str());
                            if (!task.description.empty())
                                ImGui::TextDisabled("%s", task.description.c_str());
                            ImGui::TableNextColumn();
                            ImGui::Text("%d", task.hours);
                            ImGui::TableNextColumn();
                            ImGui::Text("%.1f", task.service);
                            ImGui::TableNextColumn();
                            ImGui::Text("%.1f", task.reputation);
                            ImGui::TableNextColumn();
                            ImGui::Text("%.1f", task.contribution);
                            ImGui::TableNextColumn();
                            std::string reason;
                            const bool can = isMember &&
                                systems::OrganizationSystem::canStartTask(state, data,
                                    character, organization.id, task.id, reason);
                            ImGui::BeginDisabled(!can);
                            if (ImGui::SmallButton(("Do##" + task.id).c_str())) {
                                core::Command command;
                                command.type = core::CommandType::DoOrganizationTask;
                                command.targetId = organization.id;
                                command.actorId = task.id;
                                session.setStatus(session.execute(command).message);
                            }
                            ImGui::EndDisabled();
                            if (!can && !reason.empty() && ImGui::IsItemHovered())
                                ImGui::SetTooltip("%s", reason.c_str());
                        }
                        ImGui::EndTable();
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Promotion")) {
                    if (organization.ranks.empty()) {
                        ImGui::TextDisabled("No ranks defined.");
                    } else {
                        for (const auto& rank : organization.ranks) {
                            const bool reached = isMember &&
                                systems::OrganizationSystem::rankIndex(organization,
                                    membership->rankId) >=
                                systems::OrganizationSystem::rankIndex(organization, rank.id);
                            ImGui::TextColored(reached ? tokens::Success : tokens::Paper300,
                                "%s %s", reached ? "[x]" : "[ ]", rank.name.c_str());
                            ImGui::TextDisabled("Contribution %.0f | Service %.0f | Reputation %.0f | Loyalty %.0f",
                                rank.minimumContribution, rank.minimumService,
                                rank.minimumReputation, rank.minimumLoyalty);
                            if (!rank.promotionTaskIds.empty()) {
                                std::string tasks;
                                for (const auto& taskId : rank.promotionTaskIds) {
                                    if (!tasks.empty()) tasks += ", ";
                                    tasks += taskId;
                                }
                                ImGui::TextDisabled("Trial tasks: %s", tasks.c_str());
                            }
                            if (!rank.stockKitIds.empty() || !rank.stockKitId.empty()) {
                                std::string kits = rank.stockKitId;
                                for (const auto& kitId : rank.stockKitIds) {
                                    if (!kits.empty()) kits += ", ";
                                    if (kits.find(kitId) == std::string::npos) kits += kitId;
                                }
                                ImGui::TextDisabled("Unlocks rank-store kits: %s", kits.c_str());
                            }
                            if (!rank.promotionKitIds.empty()) {
                                std::string kits;
                                for (const auto& kitId : rank.promotionKitIds) {
                                    if (!kits.empty()) kits += ", ";
                                    kits += kitId;
                                }
                                ImGui::TextDisabled("One-time promotion kit: %s", kits.c_str());
                            }
                        }
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Perks")) {
                    for (const auto& rank : organization.ranks) {
                        ImGui::TextColored(tokens::Gold300, "%s", rank.name.c_str());
                        ImGui::TextDisabled("Stipend %d gold/day | Shop discount %.0f%% | Training discount %.0f%%",
                            rank.dailyStipend, rank.shopDiscount * 100.0,
                            rank.trainingDiscount * 100.0);
                        const auto stockIds = session.organizationStockItemIds(
                            organization.id, rank.id);
                        if (!stockIds.empty()) {
                            const bool isCurrentRank = isMember &&
                                membership->rankId == rank.id;
                            for (const auto& itemId : stockIds) {
                                const auto itemIt = session.items().items().find(itemId);
                                const std::string itemName = itemIt == session.items().items().end()
                                    ? itemId : itemIt->second.name;
                                const int price = itemIt == session.items().items().end()
                                    ? 0 : std::max(1, static_cast<int>(std::ceil(
                                        itemIt->second.value * 1.5 *
                                        (1.0 - std::clamp(rank.shopDiscount, 0.0, 0.75)))));
                                ImGui::TextDisabled("- %s (%d gold)", itemName.c_str(), price);
                                ImGui::SameLine();
                                ImGui::BeginDisabled(!isCurrentRank);
                                if (ImGui::SmallButton(("Buy##" + itemId).c_str())) {
                                    core::Command command;
                                    command.type = core::CommandType::BuyOrganizationStock;
                                    command.targetId = organization.id;
                                    command.actorId = itemId;
                                    session.setStatus(session.execute(command).message);
                                }
                                ImGui::EndDisabled();
                            }
                        }
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Projects")) {
                    const auto worldIt = state.organizationWorld.find(organization.id);
                    if (worldIt == state.organizationWorld.end()) {
                        ImGui::TextDisabled("No project has been started yet.");
                    } else {
                        const auto& world = worldIt->second;
                        if (!world.project.projectId.empty()) {
                            ImGui::TextColored(tokens::Gold300, "%s",
                                world.project.title.c_str());
                            ImGui::TextDisabled("Kind: %s | Ends day %lld | %s",
                                world.project.kind.c_str(), world.project.expiresDay,
                                world.project.outcome.c_str());
                            const float fraction = world.project.target <= 0.0 ? 0.0f
                                : static_cast<float>(world.project.progress /
                                    world.project.target);
                            ImGui::ProgressBar(std::clamp(fraction, 0.0f, 1.0f),
                                ImVec2(-1.0f, 8.0f));
                            ImGui::TextDisabled("%.1f / %.1f", world.project.progress,
                                world.project.target);
                        } else {
                            ImGui::TextDisabled("No active project.");
                        }
                        ImGui::Separator();
                        sectionHeader("Town influence");
                        if (world.influenceByTown.empty()) {
                            ImGui::TextDisabled("No influence recorded.");
                        } else {
                            for (const auto& [townId, value] : world.influenceByTown)
                                ImGui::Text("%s: %.0f", townId.c_str(), value);
                        }
                        ImGui::Separator();
                        sectionHeader("Roles");
                        if (world.roleHolders.empty()) {
                            ImGui::TextDisabled("No roles assigned.");
                        } else {
                            for (const auto& [role, npcId] : world.roleHolders) {
                                const auto* npc = findNpc(state, npcId);
                                ImGui::Text("%s: %s", role.c_str(),
                                    npc ? npc->character.name.c_str() : npcId.c_str());
                            }
                        }
                        if (!world.patronNpcId.empty()) {
                            const auto* patron = findNpc(state, world.patronNpcId);
                            ImGui::TextDisabled("Patron: %s",
                                patron ? patron->character.name.c_str()
                                       : world.patronNpcId.c_str());
                        }
                        if (!world.internalRivalNpcId.empty()) {
                            const auto* rival = findNpc(state, world.internalRivalNpcId);
                            ImGui::TextDisabled("Internal rival: %s",
                                rival ? rival->character.name.c_str()
                                      : world.internalRivalNpcId.c_str());
                        }
                        ImGui::Separator();
                        sectionHeader("Internal politics");
                        ImGui::TextDisabled("Patron influence %.1f | Rival influence %.1f | Stability %.0f",
                            world.patronInfluence, world.rivalInfluence,
                            world.politicalStability);
                        ImGui::TextWrapped("Stability scales weekly project contributions "
                            "and shapes public standing; a stronger rival may unseat the patron.");
                        if (!world.lastPoliticalEvent.empty())
                            ImGui::TextDisabled("Latest: %s", world.lastPoliticalEvent.c_str());
                        if (isMember) {
                            ImGui::BeginDisabled(world.patronNpcId.empty());
                            if (ImGui::SmallButton(("Back patron (10 gold)##intrigue-patron-" +
                                    organization.id).c_str())) {
                                core::Command command;
                                command.type = core::CommandType::OrganizationIntrigue;
                                command.targetId = organization.id;
                                command.actorId = "patron";
                                session.setStatus(session.execute(command).message);
                            }
                            ImGui::EndDisabled();
                            ImGui::SameLine();
                            ImGui::BeginDisabled(world.internalRivalNpcId.empty() ||
                                world.internalRivalNpcId == world.patronNpcId);
                            if (ImGui::SmallButton(("Back rival (10 gold)##intrigue-rival-" +
                                    organization.id).c_str())) {
                                core::Command command;
                                command.type = core::CommandType::OrganizationIntrigue;
                                command.targetId = organization.id;
                                command.actorId = "rival";
                                session.setStatus(session.execute(command).message);
                            }
                            ImGui::EndDisabled();
                        } else {
                            ImGui::TextDisabled("Join the organization to campaign for a faction.");
                        }
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Rivals")) {
                    bool anyRelation = false;
                    if (const auto relationIt = state.organizationRelations.find(
                            organization.id);
                        relationIt != state.organizationRelations.end()) {
                        for (const auto& other : organizations) {
                            if (other.id == organization.id) continue;
                            const auto scoreIt = relationIt->second.find(other.id);
                            if (scoreIt == relationIt->second.end()) continue;
                            anyRelation = true;
                            const int score = scoreIt->second;
                            const char* standing = score <= -30 ? "rival" :
                                score < 0 ? "strained" : score < 30 ? "neutral" : "allied";
                            const ImVec4 color = score <= -30 ? tokens::Cinnabar :
                                score < 0 ? tokens::Warning :
                                score < 30 ? tokens::Paper300 : tokens::Success;
                            ImGui::TextDisabled("%s", other.name.c_str());
                            ImGui::SameLine();
                            ImGui::TextColored(color, "%d (%s)", score, standing);
                        }
                    }
                    if (!anyRelation) ImGui::TextDisabled("No recorded relations.");
                    if (isMember) {
                        ImGui::Separator();
                        ImGui::Text("Rival scrutiny: %.0f%%", membership->rivalHeat);
                        ImGui::TextDisabled("Visible tasks raise scrutiny; concealment slows it.");
                    }
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
        }
        ImGui::EndChild();
        ImGui::EndTable();
    }
    endPanel();
}
void WorldScreen::drawSocietyTab(app::GameSession& session) {
    beginPanel("world-society-panel", nullptr, ImVec2(0.0f, 0.0f), true);
    const auto& state = session.state();
    const auto& town = state.currentTownId;
    const auto nameFor = [&session](const std::string& npcId) {
        if (npcId == "player") return std::string("you");
        const auto* npc = session.findNpc(npcId);
        return npc ? npc->character.name : npcId;
    };
    ImGui::TextColored(tokens::Gold500, "%s", "Local society");
    ImGui::TextWrapped("Courtships, feuds, mentorships, and the organizations shaping this town.");

    sectionHeader("Courtship and marriage");
    bool anyCourtship = false;
    for (const auto& npc : state.world.npcs) {
        if (!npc.alive || npc.settlementId != town) continue;
        if (npc.spouseId.empty() && npc.courtshipTargetId.empty()) continue;
        anyCourtship = true;
        ImGui::BulletText("%s", npc.character.name.c_str());
        ImGui::SameLine();
        if (!npc.spouseId.empty())
            ImGui::TextDisabled("married to %s", nameFor(npc.spouseId).c_str());
        else
            ImGui::TextDisabled("courting %s (%d/3)",
                nameFor(npc.courtshipTargetId).c_str(), npc.npcCourtship);
    }
    if (!anyCourtship) ImGui::TextDisabled("No public courtships or marriages here.");

    sectionHeader("Feuds and rivalries");
    bool anyFeud = false;
    for (const auto& npc : state.world.npcs) {
        if (!npc.alive || npc.settlementId != town) continue;
        for (const auto& relationship : npc.character.society.relationships) {
            if (relationship.otherCharacterId == "player" ||
                relationship.otherCharacterId < npc.persistentId) continue;
            if (relationship.namedState != "rival" &&
                relationship.namedState != "enemy") continue;
            anyFeud = true;
            ImGui::BulletText("%s vs %s: %s (%.0f)",
                npc.character.name.c_str(), nameFor(relationship.otherCharacterId).c_str(),
                relationship.namedState.c_str(), relationship.affinity);
        }
    }
    if (!anyFeud) ImGui::TextDisabled("No open feuds are common knowledge.");

    sectionHeader("Mentors and apprentices");
    bool anyMentor = false;
    for (const auto& npc : state.world.npcs) {
        if (!npc.alive || npc.settlementId != town || npc.mentorId.empty()) continue;
        anyMentor = true;
        ImGui::BulletText("%s studies under %s", npc.character.name.c_str(),
            nameFor(npc.mentorId).c_str());
    }
    if (!anyMentor) ImGui::TextDisabled("No formal apprenticeships are recorded.");

    sectionHeader("Organization pulse");
    bool anyOrg = false;
    for (const auto& organization : session.data().organizations()) {
        const auto worldIt = state.organizationWorld.find(organization.id);
        if (worldIt == state.organizationWorld.end()) continue;
        const auto& world = worldIt->second;
        if (!world.project.projectId.empty()) {
            anyOrg = true;
            ImGui::BulletText("%s: %s (%.0f/%.0f)",
                organization.name.c_str(), world.project.title.c_str(),
                world.project.progress, world.project.target);
        }
        if (!organization.headquartersTownId.empty() &&
            organization.headquartersTownId != town) continue;
        for (const auto& [role, npcId] : world.roleHolders) {
            anyOrg = true;
            ImGui::TextDisabled("%s %s: %s", organization.name.c_str(),
                role.c_str(), nameFor(npcId).c_str());
        }
    }
    if (!anyOrg) ImGui::TextDisabled("No organizations have active business here.");
    endPanel();
}

void WorldScreen::drawEventsTab(app::GameSession& session) {
    beginPanel("world-events-panel", nullptr, ImVec2(0.0f, 0.0f), true);
    const auto& events = session.events();
    const auto drawSection = [&events](const char* heading, bool worldSection) {
        ImGui::TextColored(tokens::Gold500, "%s", heading);
        bool any = false;
        for (auto iterator = events.rbegin(); iterator != events.rend(); ++iterator) {
            const bool isWorld = iterator->type == core::DomainEventType::World;
            if (isWorld != worldSection) continue;
            any = true;
            if (worldSection)
                ImGui::TextColored(tokens::Warning, "* Day %lld - %s",
                    iterator->day, iterator->message.c_str());
            else
                ImGui::BulletText("Day %lld - %s", iterator->day, iterator->message.c_str());
        }
        if (!any) ImGui::TextDisabled("Nothing recorded here yet.");
        ImGui::Separator();
    };
    drawSection("World events", true);
    drawSection("Your actions", false);
    session.markWorldEventsRead();
    endPanel();
}

} // namespace terra::ui