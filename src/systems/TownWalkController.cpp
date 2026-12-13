#include "TownWalkController.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace terra::systems {

void TownWalkController::start(std::vector<GridPoint> path,
                               std::string pendingBuildingId,
                               std::string pendingDoorId) {
    state_ = TownWalkState{};
    accumulatedSeconds_ = 0.0;
    arrival_ = false;
    state_.path = std::move(path);
    state_.pendingBuildingId = std::move(pendingBuildingId);
    state_.pendingDoorId = std::move(pendingDoorId);
    if (state_.path.empty()) return;
    state_.committed = state_.path.front();
    state_.visualFrom = state_.committed;
    state_.visualTo = state_.committed;
    if (state_.path.size() < 2) return; // already there
    state_.active = true;
    state_.nextIndex = 1;
    state_.visualTo = state_.path[state_.nextIndex];
}

void TownWalkController::cancel() {
    state_ = TownWalkState{};
    accumulatedSeconds_ = 0.0;
    arrival_ = false;
}

void TownWalkController::advance(double seconds, double secondsPerCell) {
    if (!state_.active) return;
    if (!std::isfinite(seconds) || seconds <= 0.0) return;
    if (!std::isfinite(secondsPerCell) || secondsPerCell <= 1.0e-9) return;

    accumulatedSeconds_ += seconds;
    while (state_.active && accumulatedSeconds_ + 1.0e-9 >= secondsPerCell) {
        accumulatedSeconds_ -= secondsPerCell;
        if (accumulatedSeconds_ < 0.0) accumulatedSeconds_ = 0.0;
        state_.committed = state_.path[state_.nextIndex];
        ++state_.nextIndex;
        if (state_.nextIndex >= state_.path.size()) {
            state_.active = false;
            state_.stepProgress = 0.0;
            state_.visualFrom = state_.committed;
            state_.visualTo = state_.committed;
            accumulatedSeconds_ = 0.0;
            arrival_ = true;
            break;
        }
        state_.visualFrom = state_.committed;
        state_.visualTo = state_.path[state_.nextIndex];
        state_.stepProgress = std::clamp(accumulatedSeconds_ / secondsPerCell, 0.0, 1.0);
    }
    if (state_.active)
        state_.stepProgress = std::clamp(accumulatedSeconds_ / secondsPerCell, 0.0, 1.0);
}

double TownWalkController::remainingCells() const {
    if (!state_.active || state_.path.size() < 2) return 0.0;
    const double indexLeft =
        static_cast<double>(state_.path.size() - state_.nextIndex);
    return std::max(0.0, indexLeft - state_.stepProgress);
}

bool TownWalkController::consumeArrival() {
    const bool arrived = arrival_;
    arrival_ = false;
    return arrived;
}

} // namespace terra::systems
