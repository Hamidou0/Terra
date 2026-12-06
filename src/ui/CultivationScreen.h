#pragma once

#include "app/GameSession.h"

namespace terra::ui {

class CultivationScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    float meditationHours_{8.0f};
    double masterQiAmount_{1000.0};
    char methodName_[64]{};
    int methodElementIndex_{0};
};

} // namespace terra::ui
