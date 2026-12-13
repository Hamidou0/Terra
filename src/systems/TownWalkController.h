#pragma once

#include "TownMapEngine.h"

#include <cstddef>
#include <string>
#include <vector>

namespace terra::systems {

// Transient state for a real-time walk across the town grid. The controller
// knows nothing about the world clock, the player, or rendering: the session
// feeds it elapsed seconds and the seconds required for one cell, then copies
// the committed cell into TownSpaceState.
struct TownWalkState {
    bool active{false};
    // Cell chain including the start cell. path.front() is where the walk
    // began; path.back() is the destination.
    std::vector<GridPoint> path;
    // Index of the cell currently being entered. Committed cell is
    // path[nextIndex - 1] while a walk is active.
    std::size_t nextIndex{0};
    GridPoint committed{0, 0};
    GridPoint visualFrom{0, 0};
    GridPoint visualTo{0, 0};
    // Fraction of the current segment already walked, in [0, 1).
    double stepProgress{0.0};
    // Optional building entry queued for the destination. The session consumes
    // these when the arrival flag fires.
    std::string pendingBuildingId;
    std::string pendingDoorId;

    // Cells left to enter, including the fractional part of the current one.
    double remainingCells() const {
        if (!active || path.size() < 2) return 0.0;
        const double left =
            static_cast<double>(path.size() - nextIndex) - stepProgress;
        return left > 0.0 ? left : 0.0;
    }
};

class TownWalkController {
public:
    // Starts a new walk. A path shorter than two cells is an immediate no-op;
    // callers normally reject same-cell walks before reaching this point.
    void start(std::vector<GridPoint> path, std::string pendingBuildingId = {},
               std::string pendingDoorId = {});
    void cancel();
    // Advances by real seconds. Whole cells commit as secondsPerCell is spent;
    // leftover time is retained for the next segment. A non-positive
    // secondsPerCell is ignored.
    void advance(double seconds, double secondsPerCell);

    bool active() const { return state_.active; }
    const TownWalkState& state() const { return state_; }
    // Cells still to enter, including the fractional part of the current one.
    double remainingCells() const;
    // True exactly once after a walk reaches its destination.
    bool consumeArrival();

private:
    TownWalkState state_;
    double accumulatedSeconds_{0.0};
    bool arrival_{false};
};

} // namespace terra::systems
