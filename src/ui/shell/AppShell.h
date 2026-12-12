#pragma once

#include "UiState.h"

#include <string>

namespace terra::app {
class GameSession;
enum class AppScreen;
}

namespace terra::ui {

class Assets;

// Owns the persistent chrome: left navigation rail, top status bar, settings
// modal, and status toasts. Screens render inside the content inset it sets.
class AppShell {
public:
    void begin(app::GameSession& session, app::AppScreen& screen, UiState& state,
               const Assets& assets);
    void end(app::GameSession& session, UiState& state);

    bool chromeVisible() const { return chrome_; }
    bool combatMode() const { return combat_; }
    float railWidth() const { return railWidth_; }

private:
    void drawRail(app::GameSession& session, app::AppScreen& screen, UiState& state);
    void drawTopBar(app::GameSession& session, app::AppScreen& screen, UiState& state);
    void drawSettings(app::GameSession& session, UiState& state);
    void drawToasts(app::GameSession& session);

    bool chrome_{false};
    bool combat_{false};
    float railWidth_{0.0f};
    const Assets* assets_{nullptr};
    UiState* state_{nullptr};
    std::string lastStatus_;
    double statusShownAt_{0.0};
    long long lastAutosaveDay_{-1};
};

} // namespace terra::ui
