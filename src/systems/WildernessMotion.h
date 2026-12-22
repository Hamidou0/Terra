#pragma once

#include "systems/WildernessEngine.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace terra::systems {

// One actor seeded into the transient wilderness motion layer. Actors are
// visual/runtime-only: the director still owns identity and population, while
// this layer gives each actor a deterministic roaming position on the local
// walkable/reachable grid.
struct WildernessMoverSeed {
    std::string id;
    GridPoint cell;
    double secondsPerCell{2.0};
};

// Runtime-only deterministic micromovement for wilderness actors. It never
// touches terrain or save state and does no per-frame pathfinding: each mover
// picks adjacent walkable cells with a cheap hashed walk and interpolates
// between cell centers.
class WildernessMotion {
public:
    void sync(const WildernessArea& area,
              const std::vector<WildernessMoverSeed>& seeds);
    void advance(double seconds);

    bool contains(const std::string& id) const;
    GridPoint nearestCell(const std::string& id) const;
    bool visualPosition(const std::string& id, double& x, double& y) const;
    std::size_t moverCount() const { return movers_.size(); }

private:
    struct Mover {
        std::string id;
        GridPoint current{0, 0};
        GridPoint from{0, 0};
        GridPoint to{0, 0};
        GridPoint previous{-1, -1};
        double progress{0.0};
        double pauseRemaining{0.0};
        double secondsPerCell{2.0};
        double segmentSeconds{2.0};
        std::uint64_t step{0};
        std::uint64_t rng{0};
    };

    bool allowed(int x, int y) const;
    bool chooseNext(Mover& mover) const;

    std::string areaId_;
    std::uint64_t areaSeed_{0};
    int width_{0};
    int height_{0};
    std::vector<unsigned char> allowedMask_;
    std::unordered_map<std::string, Mover> movers_;
};

} // namespace terra::systems
