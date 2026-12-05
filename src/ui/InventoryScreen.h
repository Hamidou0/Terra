#pragma once

#include "app/GameSession.h"

#include <string>

namespace terra::ui {

class InventoryScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    int runeItemIndex_{0};
    int inventorySort_{0};
    int categoryFilter_{0};
    std::string renameInstance_;
    char renameBuffer_[64]{};
};

} // namespace terra::ui
