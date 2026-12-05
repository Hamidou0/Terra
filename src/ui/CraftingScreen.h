#pragma once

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
    void drawProcessPlanner(app::GameSession& session);
    void drawResult(app::GameSession& session);

    int domainIndex_{0};
    int schematicIndex_{0};
    std::unordered_map<std::string, int> quantities_;
    std::vector<std::string> operations_;
    std::vector<int> operationAmounts_;
    core::ExecutionScores scores_;
    core::CraftResult preview_;
    core::CraftResult lastResult_;
    bool hasPreview_{false};
    bool hasResult_{false};
    char status_[256]{};
};

} // namespace terra::ui
