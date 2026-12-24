#pragma once

#include "ItemFilter.h"
#include "RecipePanel.h"
#include "app/GameSession.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::ui {

class CraftingScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    core::CraftRequest buildRequest(const app::GameSession& session) const;
    void drawMaterialPicker(app::GameSession& session);
    void drawProcessPlanner(app::GameSession& session, bool revealTargets);
    void drawMinigame(app::GameSession& session);
    void drawMinigameControls(app::GameSession& session);
    void drawMinigamePopup(app::GameSession& session);
    void startMinigame(app::GameSession& session);
    void drawResult(app::GameSession& session);
    void resetMinigame();
    void loseMinigameMaterials(app::GameSession& session);
    std::string requestSignature(const app::GameSession& session) const;

    int domainIndex_{0};
    int schematicIndex_{0};
    bool freeCraft_{false};
    std::unordered_map<std::string, int> quantities_;
    std::unordered_map<std::string, int> placements_;
    std::vector<std::string> operations_;
    std::vector<int> operationAmounts_;
    ItemFilterState materialItemFilter_;
    RecipePanelState recipePanelState_;
    bool ownedOnly_{false};
    bool showMaterialProperties_{false};
    core::ExecutionScores scores_;
    bool minigameActive_{false};
    bool minigameReady_{false};
    bool minigameFailed_{false};
    bool minigamePopupOpen_{false};
    int minigamePhase_{0};
    double minigameTime_{0.0};
    double focusTime_{0.0};
    double marker_{0.0};
    double markerDirection_{1.0};
    int hammerHits_{0};
    int hammerAttempts_{0};
    double smeltScore_{0.0};
    double quenchScore_{0.0};
    double channelScore_{0.0};
    // Rune-channel/quench controls and auto-craft execution.
    int quenchMediumIndex_{0};
    double quenchControl_{0.5};
    double runeEssence_{1.0};
    double runeResonance_{5.0};
    double lastQuenchLock_{0.0};
    double lastRuneIntegrity_{0.0};
    bool lastQuenchCracked_{false};
    bool lastRuneBound_{false};
    bool lastRuneFractured_{false};
    std::string lastRuneReason_;
    int autoCraftCount_{10};
    std::string minigameMessage_;
    std::string minigameSignature_;
    std::string minigameChallengeText_;
    systems::CraftingChallenge minigameChallenge_;
    std::unordered_map<std::string, double> minigameRequirements_;
    core::CraftResult preview_;
    core::CraftResult lastResult_;
    bool hasPreview_{false};
    bool hasResult_{false};
    char status_[256]{};
};

} // namespace terra::ui
