#pragma once

#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "systems/CellEnvironment.h"
#include "systems/TownMapEngine.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace terra::systems {

struct WorldCell {
    int x{0};
    int y{0};
    std::string biomeId;
    std::string locationId;   // authored location/town/site id when present
    std::string townId;       // owning region
    bool hasTown{false};
    bool inRegion{false};
    bool walkable{true};
    bool caveAccess{false};
    bool peakAccess{false};
    std::string caveBiome;
    std::string peakBiome;
    double qi{0.2};
    std::unordered_map<std::string, double> elements;
    std::vector<HazardInstance> hazards;
    int travelMinutes{20};

    std::string primaryHazard() const { return primaryHazardId(hazards); }
    bool hazardous() const { return !hazards.empty(); }
};

struct WorldRegion {
    std::string townId;
    int width{25};
    int height{19};
    int townX{0};
    int townY{0};
    std::vector<WorldCell> cells;

    const WorldCell* cell(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
    WorldCell* cell(int x, int y) {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
};

struct WorldCellAnchor {
    int x{0};
    int y{0};
    std::string id;
    std::string kind;       // town, location, waystation, site
    std::string townId;
};

class WorldRegionEngine {
public:
    static WorldRegion build(const registry::GameDataRegistry& data,
                             const std::string& townId, long long day,
                             std::uint64_t seed,
                             const std::vector<WorldCellAnchor>& anchors);
    static bool path(const WorldRegion& region, GridPoint from, GridPoint to,
                     std::vector<GridPoint>& path, bool avoidHazards = false,
                     double hazardPathPenalty = 0.0);
    // Free-roam intercity path: traverses any walkable generated cell,
    // including cells owned by neighbouring regions.
    static bool pathAcross(const WorldRegion& region, GridPoint from, GridPoint to,
                           std::vector<GridPoint>& path, bool avoidHazards = false,
                           double hazardPathPenalty = 0.0);
    static std::string localAreaId(const std::string& townId, int x, int y);
    static std::string biomeForLocationKind(const std::string& kind);
};

} // namespace terra::systems
