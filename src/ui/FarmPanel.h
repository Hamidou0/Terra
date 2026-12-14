#pragma once

#include "app/GameSession.h"

#include <string>
#include <vector>

namespace terra::ui {

class Assets;

// Floating per-bed farm overlay opened from a farm building. It owns only UI
// selection/picker state; all farm rules live in systems::FarmSystem and all
// mutations go through GameSession commands.
class FarmPanel {
public:
    void open(const std::string& buildingId);
    void close();
    bool isOpen() const { return open_; }
    void draw(app::GameSession& session, const Assets* assets = nullptr);

private:
    void drawGrid(app::GameSession& session, core::FarmState& farm,
                  const registry::TownBuildingDefinition& building);
    void drawDetails(app::GameSession& session, core::FarmState& farm);
    void drawCell(app::GameSession& session, core::FarmState& farm, int index,
                  int x, int y);
    void queueAction(app::GameSession& session, core::FarmActionType action);
    bool actionPreview(app::GameSession& session, core::FarmActionType action,
                       core::Command& command, systems::FarmActionPreview& preview) const;
    int selectedCount() const;
    std::vector<int> selectedIndices() const;
    void selectRange(int fromIndex, int toIndex, core::FarmState& farm);
    void resetSelection(std::size_t cellCount);

    std::string buildingId_;
    const Assets* assets_{nullptr};
    bool open_{false};
    bool centerNext_{true};
    std::vector<char> selected_;
    int lastClickedIndex_{-1};
    std::string selectedSeedId_;
    std::string selectedFertilizerId_;
    bool confirmOpen_{false};
    core::Command pendingCommand_;
    systems::FarmActionPreview pendingPreview_;
};

} // namespace terra::ui
