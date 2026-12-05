#pragma once

#include "app/GameSession.h"

#include <string>

namespace terra::ui {

class WorldScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    int activityIndex_{0};
    int activityHours_{1};
    int townIndex_{0};
    std::string lastTownId_;
    std::string selectedMerchantBuildingId_;
    int stockSort_{0};
    int sellSort_{0};
    int stockCategoryFilter_{0};
    int sellCategoryFilter_{0};
    int sellAmount_{1};
};

} // namespace terra::ui
