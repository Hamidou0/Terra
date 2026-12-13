#pragma once

#include "ItemFilter.h"
#include "TownMapPanel.h"
#include "app/GameSession.h"

#include <string>
#include <vector>

namespace terra::ui {

class WorldScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    void drawHeader(app::GameSession& session, app::AppScreen& screen);
    void drawTownTab(app::GameSession& session, app::AppScreen& screen);
    void drawTownMap(app::GameSession& session, const registry::TownDefinition& town,
                     float width, float height);
    void drawInteriorView(app::GameSession& session, const registry::TownDefinition& town,
                          float width, float height);
    void drawTownHallTab(app::GameSession& session);
    void drawExchange(app::GameSession& session, const registry::TownDefinition& town,
                      const registry::TownBuildingDefinition& building, bool available);
    void drawBuildingList(app::GameSession& session, const registry::TownDefinition& town,
                          float width, float height);
    void drawBuildingDetail(app::GameSession& session, app::AppScreen& screen,
                            const registry::TownDefinition& town, float width, float height);
    void drawPeoplePanel(app::GameSession& session, const registry::TownDefinition& town,
                         float height);
    void drawGiftPicker(app::GameSession& session);
    // Living Towns: the conversation/detail window for one NPC.
    void drawNpcDetail(app::GameSession& session);
    void appendConversation(app::GameSession& session, const std::string& topic,
                            const std::string& subjectId = "");
    void drawActivityOffer(app::GameSession& session, const std::string& activityId,
                           const std::string& buildingId, const std::string& actorId,
                           bool enabled, const std::string& disabledReason, bool compact);
    void drawTrainingArena(app::GameSession& session, app::AppScreen& screen,
                           const registry::TownDefinition& town,
                           const registry::TownBuildingDefinition& building,
                           const core::Npc* trainer, bool available);
    void drawShopServices(app::GameSession& session, const registry::TownDefinition& town,
                          const registry::TownBuildingDefinition& building, bool available);
    void drawTravelTab(app::GameSession& session);
    void drawOrganizationsTab(app::GameSession& session);
    void drawJournalTab(app::GameSession& session);
    void drawEventsTab(app::GameSession& session);
    void drawActiveActivity(app::GameSession& session);
    void drawLootPanel(app::GameSession& session);
    void drawHiddenSites(app::GameSession& session);
    void drawTravelMap(app::GameSession& session);

    int activityHours_{8};
    int exchangeStones_{1};
    TownMapPanel townMapPanel_;
    std::string selectedBuildingId_;
    bool townMapView_{true};
    std::string selectedTownId_;
    std::string selectedArenaStyleId_;
    int stockSort_{0};
    int sellSort_{0};
    ItemFilterState stockFilter_;
    ItemFilterState sellFilter_;
    ItemFilterState lootFilter_;
    ItemFilterState packFilter_;
    int sellAmount_{1};
    bool giftPickerOpen_{false};
    bool travelMapCentered_{false};
    bool travelMapExpanded_{false};
    float travelMapZoom_{1.0f};
    std::string selectedTravelNodeId_;
    std::string selectedOrganizationId_;
    std::string pendingGiftNpcId_;
    ItemFilterState giftFilter_;
    bool giftSortAsc_{true};
    std::string selectedNpcId_;
    bool npcDetailOpen_{false};
    std::string conversationNpcId_;
    std::vector<std::string> conversationLog_;
    int aboutPersonIndex_{0};
    bool confirmAttack_{false};
};

} // namespace terra::ui
