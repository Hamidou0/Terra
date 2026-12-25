#pragma once

#include "registry/GameDataRegistry.h"
#include "systems/CellEnvironment.h"
#include "systems/TownMapEngine.h"

#include <cstdint>
#include <string>
#include <vector>

namespace terra::config {
struct BalanceConfig;
}

namespace terra::systems {

class ItemCatalog;

enum class LocalCellKind {
    Grass,
    Path,
    Water,
    Tree,
    Rock,
    Lava,
    CaveFloor,
    Mushroom,
    Flower,
    Crystal,
    Sand,
    Snow,
    Ash,
    Bone,
    Cloud,
    Ruins,
    Exit,
    CaveMouth,
    PeakTrail
};

struct LocalCell {
    LocalCellKind kind{LocalCellKind::Grass};
    bool walkable{true};
    double qi{0.2};
    std::unordered_map<std::string, double> elements;
    std::vector<HazardInstance> hazards;

    std::string dominantElementId() const { return dominantElement(elements); }
    std::string primaryHazard() const { return primaryHazardId(hazards); }
};

struct LocalProp {
    std::string nodeId;
    std::string itemId;
    std::string label;
    std::string kind{"resource"}; // resource, mine, fish, hive
    int x{0};
    int y{0};
    bool hidden{false};
};

struct LocalArea {
    std::string id;
    std::string townId;
    std::string biomeId;
    std::string name;
    std::string layer{"surface"};
    int worldX{0};
    int worldY{0};
    int width{16};
    int height{11};
    GridPoint entrance{8, 9};
    bool canDescend{false};
    bool canClimb{false};
    std::string caveBiome;
    std::string peakBiome;
    std::vector<LocalCell> cells;
    std::vector<LocalProp> props;

    const LocalCell* cell(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
    LocalCell* cell(int x, int y) {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
    bool walkable(int x, int y) const {
        const auto* found = cell(x, y);
        return found != nullptr && found->walkable;
    }
};

class LocalAreaEngine {
public:
    static LocalArea generate(const registry::GameDataRegistry& data,
                              const std::string& townId, int worldX, int worldY,
                              const std::string& biomeId,
                              const std::string& layer,
                              std::uint64_t seed,
                              const std::string& parentCaveBiome = {},
                              const std::string& parentPeakBiome = {},
                              const ItemCatalog* catalog = nullptr,
                              const config::BalanceConfig* balance = nullptr);
    static bool path(const LocalArea& area, GridPoint from, GridPoint to,
                     std::vector<GridPoint>& path, bool avoidHazards = false,
                     double hazardPathPenalty = 0.0);
};

} // namespace terra::systems
