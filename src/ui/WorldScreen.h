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
};

} // namespace terra::ui
