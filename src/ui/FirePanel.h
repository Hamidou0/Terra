#pragma once

#include "app/GameSession.h"

#include <string>

namespace terra::ui {

// Floating campfire/hearth panel opened by the player while standing next to
// a lit fire. All fire rules live in systems::FireSystem and GameSession; this
// class only owns visibility and UI selection/input state.
class FirePanel {
public:
    void open() { open_ = true; }
    bool isOpen() const { return open_; }
    void draw(app::GameSession& session);

private:
    bool open_{false};
    std::string selectedItemId_;
    int quantity_{1};
    int durationMinutes_{15};
};

} // namespace terra::ui
