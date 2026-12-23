#pragma once

#include "ItemFilter.h"
#include "app/GameSession.h"
#include "components/SplitPane.h"

#include <string>

namespace terra::ui {

class Assets;

class InventoryScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen,
              const Assets* assets = nullptr);

private:
    const Assets* assets_{nullptr};
    int runeItemIndex_{0};
    int inventorySort_{0};
    ItemFilterState filter_;
    std::string renameInstance_;
    char renameBuffer_[64]{};
    std::string selectedStackId_;
    int inspectorTab_{0};
    int dropAmount_{1};
    SplitPaneState split_;
    int loadedGeneration_{-1};
};

} // namespace terra::ui
