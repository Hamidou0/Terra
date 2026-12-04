#pragma once

#include "app/GameSession.h"

namespace terra::ui {

class CultivationScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    float meditationHours_{8.0f};
};

} // namespace terra::ui
