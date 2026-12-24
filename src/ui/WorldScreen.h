#pragma once

#include "FarmPanel.h"
#include "FirePanel.h"
#include "ItemFilter.h"
#include "LocalAreaPanel.h"
#include "RealmMapPanel.h"
#include "RecipePanel.h"
#include "TownMapPanel.h"
#include "WildsMapPanel.h"
#include "app/GameSession.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::ui {

class Assets;

class WorldScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen,
              const Assets& assets);

private:
    enum class WorldScene {
        Realm,
        Local,
        Interior,
        Transit
    };
    WorldScene autoScene(const app::GameSession& session) const;
    void drawHud(app::GameSession& session, app::AppScreen& screen);
    void drawSceneToolbar(app::GameSession& session);
    // Shared header for the unified Local view (town streets, generated
    // wilderness, and authored wilds all render under the same chrome and
    // world-navigation affordances).
    void drawLocalHeader(app::GameSession& session);
    void drawScene(app::GameSession& session, app::AppScreen& screen);
    void drawMapOverlays(app::GameSession& session);
    void drawLedger(app::GameSession& session);
    void drawDirectory(app::GameSession& session);
    void drawRoutes(app::GameSession& session);
    void drawLootModal(app::GameSession& session);
    void drawSiteExploration(app::GameSession& session);
    void drawDock(app::GameSession& session);
    void drawTransitScene(app::GameSession& session);
    void switchScene(WorldScene scene);
    void drawHeader(app::GameSession& session, app::AppScreen& screen);
    void drawTownTab(app::GameSession& session, app::AppScreen& screen);
    void drawTownMap(app::GameSession& session, const registry::TownDefinition& town,
                     float width, float height);
    void drawInteriorView(app::GameSession& session, app::AppScreen& screen,
                          const registry::TownDefinition& town,
                          float width, float height);
    void drawTavernLife(app::GameSession& session, const registry::TownDefinition& town,
                        const registry::TownBuildingDefinition& building);
    void drawTavernMealAndLodging(app::GameSession& session,
                                  const registry::TownDefinition& town,
                                  const registry::TownBuildingDefinition& building,
                                  bool serviceOpen);
    void drawBuildingServices(app::GameSession& session, app::AppScreen& screen,
                              const registry::TownDefinition& town,
                              const registry::TownBuildingDefinition& building);
    void drawTownHallTab(app::GameSession& session);
    void drawPropertyView(app::GameSession& session);
    void drawExchange(app::GameSession& session, const registry::TownDefinition& town,
                      const registry::TownBuildingDefinition& building, bool available);
    void drawMarketPanel(app::GameSession& session, const registry::TownDefinition& town,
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
    void drawExamineControl(app::GameSession& session, const std::string& actorId);
    void drawObservedFacts(app::GameSession& session, const std::string& actorId);
    void drawBackgroundNpcDetail(app::GameSession& session);
    void drawBeastDetail(app::GameSession& session);
    // Unified map-actor entry: dispatches prefixed ids (bg:/beast:/real NPC).
    void openActor(app::GameSession& session, const std::string& actorId);
    // Single entry point for opening an NPC's conversation from any panel
    // (Directory, People list, interior Speak, map marker clicks).
    void openNpcConversation(app::GameSession& session, const std::string& npcId);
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
                          const registry::TownBuildingDefinition& building, bool available,
                          int section = 0);
    void drawTravelTab(app::GameSession& session);
    void drawOrganizationsTab(app::GameSession& session);
    void drawSocietyTab(app::GameSession& session);
    void drawJournalTab(app::GameSession& session);
    void drawEventsTab(app::GameSession& session);
    void drawActiveActivity(app::GameSession& session);
    void drawLootPanel(app::GameSession& session);
    void drawHiddenSites(app::GameSession& session);
    void drawTravelMap(app::GameSession& session);

    const Assets* assets_{nullptr};
    int activityHours_{8};
    int exchangeStones_{1};
    RecipePanelState recipePanelState_;
    bool stockFiltersLoaded_{false};
    int marketCaravanOrigin_{0};
    std::string auctionItemId_;
    int auctionQuantity_{1};
    int auctionMinBid_{1};
    int auctionDuration_{2};
    std::unordered_map<std::string, int> auctionBids_;
    TownMapPanel townMapPanel_;
    RealmMapPanel realmMapPanel_;
    WildsMapPanel wildsMapPanel_;
    LocalAreaPanel localAreaPanel_;
    FarmPanel farmPanel_;
    FirePanel firePanel_;
    WorldScene scene_{WorldScene::Local};
    WorldScene lastAutoScene_{WorldScene::Local};
    bool wasInLocalArea_{false};
    std::string wasLocationId_;
    bool ledgerOpen_{false};
    int ledgerTab_{0};
    bool propertyViewOpen_{false};
    std::string lastPresentPropertyId_;
    bool selectLedgerTab_{false};
    bool routesOpen_{false};
    bool lootOpen_{false};
    bool lootWasActive_{false};
    bool situationOpen_{false};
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
    int storageAmount_{1};
    std::unordered_map<std::string, int> lootTakeAmounts_;
    std::unordered_map<std::string, int> lootDropAmounts_;
    int buyAmount_{1};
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
    std::string selectedActorId_;
    bool backgroundDetailOpen_{false};
    bool beastDetailOpen_{false};
    bool bgConfirmAttack_{false};
    bool beastConfirmAttack_{false};
    int bgTopicIndex_{0};
    int lastSessionGeneration_{-1};
    bool mapOverlayResources_{false};
    bool mapOverlaySites_{false};
    bool mapOverlayServices_{false};
    // Isometric interior camera (seamless zoom/pan, runtime-only).
    float interiorZoom_{1.0f};
    TownPoint interiorPan_{0.0f, 0.0f};
    bool interiorFitPending_{true};
    std::string interiorViewBuildingId_;
};

} // namespace terra::ui
