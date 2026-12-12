#pragma once

#include "app/GameSession.h"
#include "components/SplitPane.h"

namespace terra::ui {

// Debug-only catalogue of the design system: tokens, icons, buttons, panels,
// bars, tables, split panes, and modals.
class UiGalleryScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    bool modalOpen_{false};
    SplitPaneState split_;
};

} // namespace terra::ui
