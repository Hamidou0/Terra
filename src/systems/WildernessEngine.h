#pragma once

#include "registry/GameDataRegistry.h"
#include "systems/CellEnvironment.h"
#include "systems/TownMapEngine.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace terra::config {
struct BalanceConfig;
}

namespace terra::systems {

class ItemCatalog;
struct GatherEnvironment;

// One unified procedural wilderness model. Authored wilds locations and
// generated regional local areas are both adapters over this engine; terrain
// is deterministic from a stable area identity, while population comes from
// WildernessDirector + persisted director pressure state.
enum class WildernessCellKind {
    Grass, Path, Water, Tree, Rock, Flower, Field, Garden,
    Resource, Hive, Camp, Waystation, Exit, Lava, CaveFloor, Mushroom,
    Crystal, Sand, Snow, Ash, Bone, Cloud, Ruins, CaveMouth, PeakTrail
};

struct WildernessCell {
    WildernessCellKind kind{WildernessCellKind::Grass};
    bool walkable{true};
    double qi{0.2};
    std::unordered_map<std::string, double> elements;
    std::vector<HazardInstance> hazards;

    std::string dominantElementId() const { return dominantElement(elements); }
    std::string primaryHazard() const { return primaryHazardId(hazards); }
};

struct WildernessResourceNode {
    std::string nodeId; // stable hash(areaId, cell, itemId)
    std::string itemId;
    std::string label;
    std::string kind{"resource"}; // resource, mine, fish, hive
    int x{0};
    int y{0};
    bool hidden{false};
    // Reserved detection channels. v1 hidden nodes only reveal through
    // Divine Sense; "soul" is accepted for a future third-eye-gated detector.
    std::vector<std::string> revealChannels{"divine"};
    double detectionDifficulty{0.0};
    double revealRadius{0.0};
    int regrowDays{1};
    double abundance{1.0};
    std::string toolCategory;
    int toolTierMin{0};
    int minDivineSense{0};
    std::string poolId;
};

struct WildernessLair {
    std::string id;
    std::string kind{"bandit"};
    std::string name;
    int x{0};
    int y{0};
};

struct WildernessArea {
    std::string id;
    std::string locationId; // authored location id when applicable
    std::string townId;
    std::string biomeId;
    std::string layer{"surface"};
    std::string templateKind;
    std::string name;
    int worldX{0};
    int worldY{0};
    int width{64};
    int height{48};
    GridPoint entrance{32, 45};
    std::uint64_t seed{0};
    bool canDescend{false};
    bool canClimb{false};
    std::string caveBiome;
    std::string peakBiome;
    std::vector<WildernessCell> cells;
    std::vector<char> reachableMask;
    std::vector<WildernessResourceNode> resources;
    std::vector<WildernessLair> lairs;

    const WildernessCell* cell(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
    WildernessCell* cell(int x, int y) {
        if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < cells.size() ? &cells[index] : nullptr;
    }
    bool walkable(int x, int y) const {
        const auto* found = cell(x, y);
        return found != nullptr && found->walkable;
    }
    bool reachable(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return false;
        const std::size_t index = static_cast<std::size_t>(y) *
            static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        return index < reachableMask.size() && reachableMask[index] != 0;
    }
    std::size_t index(int x, int y) const {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
            static_cast<std::size_t>(x);
    }
};

struct WildernessResourceSeed {
    std::string itemId;
    double abundance{1.0};
    bool hive{false};
    bool hidden{false};
    std::string toolCategory;
    int toolTierMin{0};
    int minDivineSense{0};
    std::string poolId;
};

// Everything needed to reconstruct an area deterministically. Callers build
// this from either an authored LocationDefinition or a regional local cell.
struct WildernessAreaSpec {
    std::string id;
    std::string locationId;
    std::string townId;
    std::string templateKind;
    std::string biomeId;
    std::string layer{"surface"};
    std::string name;
    int worldX{0};
    int worldY{0};
    bool canDescend{false};
    bool canClimb{false};
    std::string caveBiome;
    std::string peakBiome;
    std::vector<WildernessResourceSeed> resources;
};

class WildernessEngine {
public:
    static std::uint64_t seedFor(const std::string& areaId);
    static std::pair<int, int> dimensionsFor(const std::string& templateKind,
                                             const std::string& layer);
    static std::string areaIdForLocation(const registry::LocationDefinition& location);
    static std::string areaIdForLocal(const std::string& townId, int worldX,
                                      int worldY, const std::string& layer);
    static std::string resourceNodeId(const std::string& areaId, int x, int y,
                                      const std::string& itemId);
    static std::string lairIdFor(const std::string& areaId, int ordinal);

    // When `catalog` is supplied, biome/location gathering pools are resolved
    // through the shared catalog in addition to explicit authored resources.
    static WildernessAreaSpec specForLocation(
        const registry::LocationDefinition& location,
        const registry::GameDataRegistry& data,
        const ItemCatalog* catalog = nullptr,
        const config::BalanceConfig* balance = nullptr,
        const GatherEnvironment* environment = nullptr);
    static WildernessAreaSpec specForLocal(
        const registry::GameDataRegistry& data, const std::string& townId,
        int worldX, int worldY, const std::string& biomeId,
        const std::string& layer, const std::string& parentCaveBiome = {},
        const std::string& parentPeakBiome = {},
        const ItemCatalog* catalog = nullptr,
        const config::BalanceConfig* balance = nullptr,
        const GatherEnvironment* environment = nullptr);

    static WildernessArea generate(const registry::GameDataRegistry& data,
                                   const WildernessAreaSpec& spec,
                                   std::uint64_t seedOverride = 0);
    static bool path(const WildernessArea& area, GridPoint from, GridPoint to,
                     std::vector<GridPoint>& path, bool avoidHazards = false,
                     double hazardPathPenalty = 0.0);
    static bool inBounds(const WildernessArea& area, int x, int y);
};

} // namespace terra::systems
