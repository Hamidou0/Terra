#pragma once

#include <algorithm>

namespace terra::core {

// Hunger and sleepNeed rise toward 100 (bad). Fatigue values are remaining
// capacity: 100 is fresh, 0 is fully depleted. hoursAwake is the literal sleep
// debt clock; the realm/stage threshold decides when it starts to bite.
// conditionAttributeMultiplier is refreshed by NeedsEngine and folded into
// effective attribute values so hunger, fatigue, and sleep debt weaken
// every check.
struct NeedsState {
    double hunger{0.0};
    double sleepNeed{0.0};
    double hoursAwake{0.0};
    // Clock hours slept without a waking gap. Reaching the reset threshold
    // clears hoursAwake entirely; a shorter rest only subtracts its duration.
    double consecutiveSleepHours{0.0};
    double physicalFatigue{100.0};
    double mentalFatigue{100.0};
    double conditionAttributeMultiplier{1.0};
    double hungerAttributeMultiplier{1.0};
    double fatigueAttributeMultiplier{1.0};
    double sleepAttributeMultiplier{1.0};

    double limitingFatigue() const {
        return std::min(physicalFatigue, mentalFatigue);
    }

    // Wellbeing displays: 100 good, 0 bad. Only hunger and sleep need are
    // bad-high internally; fatigue pools are already remaining capacity.
    double satiationPercent() const {
        return std::clamp(100.0 - hunger, 0.0, 100.0);
    }
    double restedPercent() const {
        return std::clamp(100.0 - sleepNeed, 0.0, 100.0);
    }
};

} // namespace terra::core
