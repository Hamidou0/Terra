#pragma once

#include <string>

namespace terra::ui {

// Ephemeral presentation state shared by the shell and screens. Game data stays
// in GameSession; this holds only selections, layout flags, and preferences.
struct UiState {
    bool railCollapsed{false};
    bool settingsOpen{false};
    // Autosave once per world day when a character is active.
    bool autosaveEnabled{true};
    bool toastLogOpen{false};

    int textScaleIndex{1};
    int appliedTextScaleIndex{1};
    bool clockSpeedChanged{false};

    bool verboseCombatLog{false};
    bool showRawDamage{false};

    int worldTab{0};
    int characterTab{0};
    int inventoryTab{0};
    int cultivationTab{0};
    int craftingTab{0};
    int combatLogTab{0};

    bool travelMapExpanded{false};

    std::string selectedTownId;
    std::string selectedBuildingId;
    std::string selectedNpcId;
    std::string selectedItemId;
};

} // namespace terra::ui
