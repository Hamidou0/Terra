#pragma once

#include "app/GameSession.h"

namespace terra::ui {

class MainMenuScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen, bool& quitRequested);
};

} // namespace terra::ui
