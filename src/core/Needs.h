#pragma once

#include <algorithm>

namespace terra::core {

// Hunger and sleepNeed rise toward 100 (bad). Fatigue values are remaining
// capacity: 100 is fresh, 0 is fully depleted.
struct NeedsState {
    double hunger{0.0};
    double sleepNeed{0.0};
    double physicalFatigue{100.0};
    double mentalFatigue{100.0};

    double limitingFatigue() const {
        return std::min(physicalFatigue, mentalFatigue);
    }
};

} // namespace terra::core
