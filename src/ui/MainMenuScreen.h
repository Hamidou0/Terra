#pragma once

#include "app/GameSession.h"

namespace terra::ui {

class CharacterCreationScreen;

class MainMenuScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen, bool& quitRequested,
              CharacterCreationScreen& characterCreation);
};

} // namespace terra::ui
