#pragma once

#include "registry/GameDataRegistry.h"
#include "systems/TownMapEngine.h"

#include <string>
#include <vector>

namespace terra::systems {

enum class WildsCellKind {
    Grass,
    Path,
    Water,
    Tree,
    Rock,
    Flower,
    Mushroom,
    Field,
    Garden,
    Resource,
    Hive,
    Camp,
    Waystation,
    Exit
};

struct WildsCell {
    WildsCellKind kind{WildsCellKind::Grass};
    bool walkable{true};
};

struct WildsProp {
    std::string nodeId;
    std::string itemId;
    std::string label;
    WildsCellKind kind{WildsCellKind::Resource};
    int x{0};
    int y{0};
    bool hive{false};
    bool hidden{false};
};

struct WildsMap {
    std::string areaId;
    std::string locationId;
    std::string locationKind;
    int width{20};
    int height{14};
    std::vector<WildsCell> cells;
    std::vector<WildsProp> props;
    GridPoint entrance{10, 12};

    const WildsCell* cell(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
    WildsCell* cell(int x, int y) {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
    bool walkable(int x, int y) const {
        const WildsCell* found = cell(x, y);
        return found != nullptr && found->walkable;
    }
};

// Deterministic local wilderness generator. No save state is produced: the
// same location id + world template always rebuilds the same map, and loading
// outdoors simply spawns at the entrance.
class WildsMapEngine {
public:
    static WildsMap generate(const registry::LocationDefinition& location,
                             const registry::GameDataRegistry& data);
    static bool path(const WildsMap& map, GridPoint from, GridPoint to,
                     std::vector<GridPoint>& path);
};

} // namespace terra::systems
