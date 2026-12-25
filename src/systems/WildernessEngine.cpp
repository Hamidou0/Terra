#include "systems/GatheringResolver.h"
#include "systems/GridPath.h"
#include "WildernessEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>

namespace terra::systems {
namespace {

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9E3779B97F4A7C15ull;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    return value ^ (value >> 31);
}

double unit(std::uint64_t value) {
    return static_cast<double>(mix64(value) >> 11) *
        (1.0 / 9007199254740992.0);
}

std::uint64_t hashString(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

std::uint64_t cellHash(std::uint64_t seed, int x, int y, std::uint64_t salt = 0) {
    return mix64(seed ^ (static_cast<std::uint64_t>(x) * 73856093ull) ^
        (static_cast<std::uint64_t>(y) * 19349663ull) ^ salt);
}

double latticeNoise(std::uint64_t seed, int x, int y, std::uint64_t salt = 0) {
    return unit(cellHash(seed, x, y, salt));
}

// Smooth bilinear value noise over the cell grid. Deterministic from seed.
double valueNoise(std::uint64_t seed, int x, int y, int scale,
                  std::uint64_t salt = 0) {
    if (scale <= 1) return latticeNoise(seed, x, y, salt);
    const int gx = x / scale;
    const int gy = y / scale;
    const double fx = static_cast<double>(x - gx * scale) /
        static_cast<double>(scale);
    const double fy = static_cast<double>(y - gy * scale) /
        static_cast<double>(scale);
    const double sx = fx * fx * (3.0 - 2.0 * fx);
    const double sy = fy * fy * (3.0 - 2.0 * fy);
    const double a = latticeNoise(seed, gx, gy, salt);
    const double b = latticeNoise(seed, gx + 1, gy, salt);
    const double c = latticeNoise(seed, gx, gy + 1, salt);
    const double d = latticeNoise(seed, gx + 1, gy + 1, salt);
    const double top = a + (b - a) * sx;
    const double bottom = c + (d - c) * sx;
    return top + (bottom - top) * sy;
}

std::string familyFor(const registry::GameDataRegistry& data,
                      const WildernessAreaSpec& spec) {
    if (const auto* biome = data.biome(spec.biomeId)) return biome->family;
    if (spec.layer == "cave") return "cave";
    if (spec.layer == "peak") return "peak";
    const std::string& kind = spec.templateKind;
    if (kind == "cliffside" || kind == "peak") return "earth";
    if (kind == "spirit_spring") return "arcane";
    if (kind == "riverbank") return "water";
    if (kind == "garden") return "verdant";
    return "verdant";
}

bool blocksMovement(WildernessCellKind kind) {
    return kind == WildernessCellKind::Tree || kind == WildernessCellKind::Rock ||
        kind == WildernessCellKind::Water || kind == WildernessCellKind::Lava ||
        kind == WildernessCellKind::Crystal || kind == WildernessCellKind::Ruins ||
        kind == WildernessCellKind::Bone;
}

WildernessCellKind familyKind(const std::string& family, double roll) {
    if (family == "water") {
        if (roll < 0.20) return WildernessCellKind::Water;
        if (roll < 0.34) return WildernessCellKind::Grass;
        return WildernessCellKind::Path;
    }
    if (family == "earth") {
        if (roll < 0.26) return WildernessCellKind::Rock;
        if (roll < 0.46) return WildernessCellKind::Sand;
        return WildernessCellKind::Grass;
    }
    if (family == "sky") {
        if (roll < 0.24) return WildernessCellKind::Cloud;
        if (roll < 0.40) return WildernessCellKind::Rock;
        return WildernessCellKind::Grass;
    }
    if (family == "volcanic") {
        if (roll < 0.18) return WildernessCellKind::Lava;
        if (roll < 0.50) return WildernessCellKind::Ash;
        return WildernessCellKind::Rock;
    }
    if (family == "blight") {
        if (roll < 0.16) return WildernessCellKind::Bone;
        if (roll < 0.40) return WildernessCellKind::Ash;
        return WildernessCellKind::Rock;
    }
    if (family == "arcane") {
        if (roll < 0.15) return WildernessCellKind::Crystal;
        if (roll < 0.27) return WildernessCellKind::Ruins;
        return WildernessCellKind::Grass;
    }
    if (family == "cave") {
        if (roll < 0.14) return WildernessCellKind::Water;
        if (roll < 0.32) return WildernessCellKind::Crystal;
        if (roll < 0.56) return WildernessCellKind::Rock;
        return WildernessCellKind::CaveFloor;
    }
    if (family == "peak") {
        if (roll < 0.22) return WildernessCellKind::Snow;
        if (roll < 0.46) return WildernessCellKind::Rock;
        if (roll < 0.56) return WildernessCellKind::Cloud;
        return WildernessCellKind::Grass;
    }
    // Verdant family: fields/gardens tint some grass patches.
    if (roll < 0.16) return WildernessCellKind::Tree;
    if (roll < 0.24) return WildernessCellKind::Mushroom;
    if (roll < 0.34) return WildernessCellKind::Grass;
    return WildernessCellKind::Path;
}

std::string resourceKindFor(const std::string& itemId) {
    if (itemId.find("ore") != std::string::npos ||
        itemId.find("crystal") != std::string::npos ||
        itemId == "magicite_core" || itemId == "starforged_ore" ||
        itemId == "slag")
        return "mine";
    if (itemId.find("fish") != std::string::npos ||
        itemId == "freshwater_pearl")
        return "fish";
    if (itemId == "honey") return "hive";
    if (itemId == "mushroom") return "mushroom";
    return "resource";
}

int countOccupiedAt(const WildernessArea& area, int x, int y) {
    int count = 0;
    for (const auto& node : area.resources)
        if (node.x == x && node.y == y) ++count;
    for (const auto& lair : area.lairs)
        if (lair.x == x && lair.y == y) ++count;
    return count;
}

// Deterministically pick a free reachable cell using a hashed probe sequence.
bool pickReachableCell(const WildernessArea& area, std::uint64_t salt,
                       int maxOccupancy, GridPoint& out,
                       bool preferHazards = false) {
    std::vector<GridPoint> candidates;
    candidates.reserve(static_cast<std::size_t>(area.width) * area.height / 2);
    std::vector<GridPoint> hazardCandidates;
    for (int y = 1; y < area.height - 1; ++y)
        for (int x = 1; x < area.width - 1; ++x)
            if (area.reachable(x, y) && area.walkable(x, y) &&
                !(x == area.entrance.x && y == area.entrance.y)) {
                const auto* cell = area.cell(x, y);
                if (preferHazards && cell != nullptr && !cell->hazards.empty())
                    hazardCandidates.push_back({x, y});
                else
                    candidates.push_back({x, y});
            }
    if (preferHazards && !hazardCandidates.empty()) {
        candidates.insert(candidates.end(), hazardCandidates.begin(),
            hazardCandidates.end());
    }
    if (candidates.empty()) return false;
    // Deterministic Fisher-Yates driven by the terrain/director salt.
    for (std::size_t i = candidates.size(); i > 1; --i) {
        const std::size_t j = static_cast<std::size_t>(
            mix64(salt ^ static_cast<std::uint64_t>(i) * 0x9E3779B97F4A7C15ull) %
            i);
        std::swap(candidates[i - 1], candidates[j]);
    }
    if (preferHazards) {
        // Keep hazard candidates first so rare hidden rewards sit inside
        // hazard pockets whenever one exists.
        std::stable_partition(candidates.begin(), candidates.end(),
            [&area](GridPoint point) {
                const auto* cell = area.cell(point.x, point.y);
                return cell != nullptr && !cell->hazards.empty();
            });
    }
    for (const auto& point : candidates) {
        if (countOccupiedAt(area, point.x, point.y) >= maxOccupancy) continue;
        out = point;
        return true;
    }
    return false;
}

} // namespace

std::uint64_t WildernessEngine::seedFor(const std::string& areaId) {
    return hashString("wilderness|" + areaId);
}

std::pair<int, int> WildernessEngine::dimensionsFor(const std::string&,
                                                    const std::string& layer) {
    // Large-map targets (configuration fallback values). Unknown template
    // kinds and layers receive the same safe defaults, never 0x0.
    if (layer == "cave" || layer == "peak") return {48, 32};
    return {64, 48};
}

std::string WildernessEngine::areaIdForLocation(
        const registry::LocationDefinition& location) {
    return "wilds:" + location.id + ":" + location.townId;
}

std::string WildernessEngine::areaIdForLocal(const std::string& townId,
                                             int worldX, int worldY,
                                             const std::string& layer) {
    return "local:" + townId + ":" + std::to_string(worldX) + ":" +
        std::to_string(worldY) + ":" + layer;
}

std::string WildernessEngine::resourceNodeId(const std::string& areaId, int x,
                                             int y, const std::string& itemId) {
    const std::uint64_t hash = mix64(hashString(areaId) ^
        (static_cast<std::uint64_t>(x) * 73856093ull) ^
        (static_cast<std::uint64_t>(y) * 19349663ull) ^
        (hashString(itemId) * 83492791ull));
    std::ostringstream out;
    out << std::hex << std::setfill('0') << std::setw(16) << hash;
    return out.str();
}

std::string WildernessEngine::lairIdFor(const std::string& areaId, int ordinal) {
    return "lair:" + areaId + ":" + std::to_string(ordinal);
}

WildernessAreaSpec WildernessEngine::specForLocation(
        const registry::LocationDefinition& location,
        const registry::GameDataRegistry& data,
        const ItemCatalog* catalog,
        const config::BalanceConfig* balance,
        const GatherEnvironment* environment) {
    WildernessAreaSpec spec;
    spec.id = areaIdForLocation(location);
    spec.locationId = location.id;
    spec.townId = location.townId;
    spec.templateKind = location.kind;
    spec.layer = "surface";
    spec.worldX = 0;
    spec.worldY = 0;
    // Authored locations pick a biome family from their kind for unified
    // terrain rules, while preserving the location id/name/resources.
    std::string biomeId;
    if (location.kind == "forest") biomeId = "old_forest";
    else if (location.kind == "fields") biomeId = "river_meadow";
    else if (location.kind == "garden") biomeId = "river_meadow";
    else if (location.kind == "riverbank") biomeId = "river_meadow";
    else if (location.kind == "cliffside") biomeId = "stone_ridge";
    else if (location.kind == "peak") biomeId = "moonlit_summit";
    else if (location.kind == "spirit_spring") biomeId = "moonwell_glade";
    else biomeId = "river_meadow";
    if (data.biome(biomeId) == nullptr) {
        for (const auto& biome : data.biomes())
            if (biome.layer == "surface") { biomeId = biome.id; break; }
    }
    spec.biomeId = biomeId;
    const auto* biome = data.biome(biomeId);
    spec.name = location.name;
    spec.canDescend = biome != nullptr && biome->caveAccess;
    spec.canClimb = biome != nullptr && biome->peakAccess;
    spec.caveBiome = biome != nullptr && !biome->caveBiome.empty()
        ? biome->caveBiome : "crystal_cavern";
    spec.peakBiome = biome != nullptr && !biome->peakBiome.empty()
        ? biome->peakBiome : "moonlit_summit";
    for (const auto& resource : location.resources) {
        spec.resources.push_back({resource.itemId, resource.abundance,
                                  resource.hive});
    }
    if (spec.resources.empty() && biome != nullptr) {
        for (const auto& itemId : biome->resources)
            spec.resources.push_back({itemId, 1.0, false});
    }
    if (catalog != nullptr) {
        std::set<std::string> have;
        for (const auto& seed : spec.resources) have.insert(seed.itemId);
        // Location pools use the location's own ambient Qi and authored
        // explicit resources; only selected pool items not already authored
        // are appended.
        const auto pooled = GatheringResolver::resourcesForLocation(
            location, data, *catalog, balance, environment);
        for (const auto& resource : pooled) {
            if (!have.insert(resource.itemId).second) continue;
            spec.resources.push_back({resource.itemId, resource.abundance,
                resource.hive, resource.hidden, resource.toolCategory,
                resource.toolTierMin, resource.minDivineSense, resource.poolId});
        }
    }
    return spec;
}

WildernessAreaSpec WildernessEngine::specForLocal(
        const registry::GameDataRegistry& data, const std::string& townId,
        int worldX, int worldY, const std::string& biomeId,
        const std::string& layer, const std::string& parentCaveBiome,
        const std::string& parentPeakBiome, const ItemCatalog* catalog,
        const config::BalanceConfig* balance, const GatherEnvironment* environment) {
    WildernessAreaSpec spec;
    spec.id = areaIdForLocal(townId, worldX, worldY, layer);
    spec.townId = townId;
    spec.templateKind = layer;
    spec.biomeId = biomeId;
    spec.layer = layer;
    spec.worldX = worldX;
    spec.worldY = worldY;
    const auto* biome = data.biome(biomeId);
    const std::string name = biome != nullptr ? biome->name : "Wilderness";
    spec.name = layer == "cave" ? "Cave beneath " + name
        : layer == "peak" ? "Peak above " + name : name;
    // Local surface entry/exit contract (plan §5.4): a generated local surface
    // map only exposes a cave/peak link when its parent world cell actually
    // has access and supplies the paired parent layer target. Authored wilds
    // locations still use specForLocation's template/biome canDescend.
    spec.canDescend = layer == "surface" && biome != nullptr &&
        biome->caveAccess && !parentCaveBiome.empty();
    spec.canClimb = layer == "surface" && biome != nullptr &&
        biome->peakAccess && !parentPeakBiome.empty();
    spec.caveBiome = parentCaveBiome.empty()
        ? (biome != nullptr && biome->caveAccess ? biome->caveBiome : std::string{})
        : parentCaveBiome;
    spec.peakBiome = parentPeakBiome.empty()
        ? (biome != nullptr && biome->peakAccess ? biome->peakBiome : std::string{})
        : parentPeakBiome;
    if (biome != nullptr) {
        for (const auto& itemId : biome->resources)
            spec.resources.push_back({itemId, 1.0, false});
        if (catalog != nullptr) {
            std::set<std::string> have;
            for (const auto& seed : spec.resources) have.insert(seed.itemId);
            const auto pooled = GatheringResolver::resourcesForBiome(
                *biome, data, *catalog, spec.id, layer, townId, balance, environment);
            for (const auto& resource : pooled) {
                if (!have.insert(resource.itemId).second) continue;
                spec.resources.push_back({resource.itemId, resource.abundance,
                    resource.hive, resource.hidden, resource.toolCategory,
                    resource.toolTierMin, resource.minDivineSense, resource.poolId});
            }
        }
    }
    return spec;
}

WildernessArea WildernessEngine::generate(const registry::GameDataRegistry& data,
                                          const WildernessAreaSpec& spec,
                                          std::uint64_t seedOverride) {
    WildernessArea area;
    area.id = spec.id;
    area.locationId = spec.locationId;
    area.townId = spec.townId;
    area.biomeId = spec.biomeId;
    area.layer = spec.layer.empty() ? "surface" : spec.layer;
    area.templateKind = spec.templateKind;
    area.name = spec.name;
    area.worldX = spec.worldX;
    area.worldY = spec.worldY;
    area.canDescend = spec.canDescend;
    area.canClimb = spec.canClimb;
    area.caveBiome = spec.caveBiome;
    area.peakBiome = spec.peakBiome;
    area.seed = seedOverride != 0 ? seedOverride : seedFor(area.id);
    const auto [width, height] = dimensionsFor(area.templateKind, area.layer);
    area.width = width;
    area.height = height;
    area.entrance = {area.width / 2, area.height - 2};

    const auto* biome = data.biome(area.biomeId);
    const std::string family = familyFor(data, spec);
    const double qiMin = biome != nullptr ? biome->qiMinimum : 0.2;
    const double qiMax = biome != nullptr ? biome->qiMaximum : 0.6;
    std::unordered_map<std::string, double> baseElements;
    if (biome != nullptr) {
        for (const auto& [id, weight] : biome->elements)
            if (weight > 0.0) baseElements[id] = weight;
    }

    area.cells.assign(static_cast<std::size_t>(area.width) *
        static_cast<std::size_t>(area.height), WildernessCell{});
    for (int y = 0; y < area.height; ++y) {
        for (int x = 0; x < area.width; ++x) {
            WildernessCell cell;
            const bool border = x == 0 || y == 0 || x == area.width - 1 ||
                y == area.height - 1;
            const double roll = valueNoise(area.seed, x, y, 5, 0x1111ull) * 0.78 +
                valueNoise(area.seed, x, y, 2, 0x2222ull) * 0.22;
            if (border) {
                cell.kind = (family == "cave" || family == "peak" ||
                             family == "earth") ? WildernessCellKind::Rock
                    : WildernessCellKind::Tree;
                cell.walkable = false;
            } else {
                cell.kind = familyKind(family, roll);
                // Field/garden templates scatter distinct ground kinds.
                if (spec.templateKind == "fields" &&
                    cell.kind == WildernessCellKind::Grass &&
                    unit(cellHash(area.seed, x, y, 0x3333ull)) < 0.35)
                    cell.kind = WildernessCellKind::Field;
                else if (spec.templateKind == "garden" &&
                    cell.kind == WildernessCellKind::Grass &&
                    unit(cellHash(area.seed, x, y, 0x4444ull)) < 0.35)
                    cell.kind = WildernessCellKind::Garden;
                else if (cell.kind == WildernessCellKind::Grass &&
                    unit(cellHash(area.seed, x, y, 0x5555ull)) < 0.05)
                    cell.kind = WildernessCellKind::Flower;
                cell.walkable = !blocksMovement(cell.kind);
            }
            cell.qi = qiMin + unit(cellHash(area.seed, x, y, 0x6666ull)) *
                std::max(0.0, qiMax - qiMin);
            for (const auto& [elementId, weight] : baseElements) {
                std::uint64_t hash = 1469598103934665603ull;
                for (unsigned char c : elementId) {
                    hash ^= c;
                    hash *= 1099511628211ull;
                }
                cell.elements[elementId] = weight * (0.75 + 0.5 *
                    unit(cellHash(area.seed, x, y, mix64(hash ^ 0xE1E3E5E7ull))));
            }
            *area.cell(x, y) = cell;
        }
    }

    // River biomes carry one continuous, winding watercourse from edge to
    // edge. It is carved before the trails so trail crossings remain walkable
    // fords/bridges and the map stays traversable.
    std::vector<int> riverCenterByRow;
    if (biome != nullptr && biome->river && area.layer == "surface") {
        riverCenterByRow.assign(static_cast<std::size_t>(area.height), -1);
        const int sideSign = unit(cellHash(area.seed, 0, 0, 0xA101ull)) < 0.5 ? -1 : 1;
        const int riverBase = std::clamp(
            area.width / 2 + sideSign * std::max(4, area.width / 6),
            5, std::max(5, area.width - 6));
        const int amplitude = std::max(2, area.width / 11);
        int centerX = riverBase;
        for (int y = 0; y < area.height; ++y) {
            const double meander =
                valueNoise(area.seed, y, 0, 11, 0xA102ull) * 0.65 +
                valueNoise(area.seed, y, 0, 5, 0xA103ull) * 0.35;
            const int targetX = std::clamp(
                riverBase + static_cast<int>(std::lround((meander - 0.5) * 2.0 * amplitude)),
                3, area.width - 4);
            centerX += std::clamp(targetX - centerX, -1, 1);
            riverCenterByRow[static_cast<std::size_t>(y)] = centerX;
            const int extra =
                valueNoise(area.seed, centerX, y, 6, 0xA104ull) > 0.72 ? 1 : 0;
            for (int dx = -1; dx <= 1 + extra; ++dx) {
                const int x = centerX + dx;
                if (x < 0 || x >= area.width) continue;
                if (auto* cell = area.cell(x, y)) {
                    cell->kind = WildernessCellKind::Water;
                    cell->walkable = false;
                }
            }
        }
    }

    // Carve a winding main trail plus branch trails so most of the map is
    // reachable. This is deterministic from the seed and independent of day.
    const auto carve = [&area](int x, int y, WildernessCellKind kind) {
        if (auto* cell = area.cell(x, y)) {
            cell->walkable = true;
            // Keep distinct landmarks at the entrance/exit carved later.
            if (cell->kind != WildernessCellKind::Exit &&
                cell->kind != WildernessCellKind::CaveMouth &&
                cell->kind != WildernessCellKind::PeakTrail)
                cell->kind = kind;
        }
    };
    int pathX = area.entrance.x;
    for (int y = area.entrance.y; y >= 2; --y) {
        carve(pathX, y, WildernessCellKind::Path);
        if (y % 4 == 0) {
            pathX += unit(cellHash(area.seed, y, 0, 0x1010ull)) < 0.5 ? 1 : -1;
            pathX = std::clamp(pathX, 3, area.width - 4);
            carve(pathX, y, WildernessCellKind::Path);
            carve(pathX + (pathX > area.entrance.x ? -1 : 1), y,
                  WildernessCellKind::Path);
        }
    }
    // Two diagonal branches across the map improve connectivity and give
    // wildlife paths to roam.
    const int side = unit(cellHash(area.seed, 0, 0, 0x2020ull)) < 0.5 ? -1 : 1;
    for (int step = 0; step < area.height - 4; ++step) {
        const int y = std::clamp(area.entrance.y - 2 - step, 2, area.height - 3);
        const int x = std::clamp(area.entrance.x + side * (step / 2), 3,
                                 area.width - 4);
        carve(x, y, WildernessCellKind::Path);
    }
    const int topX = std::clamp(area.entrance.x + 3, 3, area.width - 4);
    for (int y = area.entrance.y - 1; y >= 2; --y)
        carve(topX, y, WildernessCellKind::Path);
    if (!riverCenterByRow.empty()) {
        // A cross-map causeway bridges the river at mid-map and guarantees
        // both banks are reachable from the entrance trail network.
        const int crossingY = area.height / 2;
        for (int x = 3; x <= area.width - 4; ++x)
            carve(x, crossingY, WildernessCellKind::Path);
    }
    if (auto* entrance = area.cell(area.entrance.x, area.entrance.y)) {
        entrance->kind = WildernessCellKind::Exit;
        entrance->walkable = true;
    }
    if (area.canDescend) {
        if (auto* mouth = area.cell(topX, 2)) {
            mouth->kind = WildernessCellKind::CaveMouth;
            mouth->walkable = true;
        }
    }
    if (area.canClimb) {
        const int peakX = std::clamp(topX + (area.canDescend ? 3 : 0), 3,
                                     area.width - 4);
        for (int x = std::min(topX, peakX); x <= std::max(topX, peakX); ++x)
            carve(x, 2, WildernessCellKind::Path);
        if (auto* trail = area.cell(peakX, 2)) {
            trail->kind = WildernessCellKind::PeakTrail;
            trail->walkable = true;
        }
    }

    // Reachability mask from the entrance.
    area.reachableMask.assign(area.cells.size(), 0);
    {
        std::deque<GridPoint> frontier;
        frontier.push_back(area.entrance);
        area.reachableMask[area.index(area.entrance.x, area.entrance.y)] = 1;
        const int dx[] = {1, -1, 0, 0};
        const int dy[] = {0, 0, 1, -1};
        while (!frontier.empty()) {
            const GridPoint current = frontier.front();
            frontier.pop_front();
            for (int i = 0; i < 4; ++i) {
                const int nx = current.x + dx[i];
                const int ny = current.y + dy[i];
                if (!area.walkable(nx, ny)) continue;
                const std::size_t next = area.index(nx, ny);
                if (area.reachableMask[next]) continue;
                area.reachableMask[next] = 1;
                frontier.push_back({nx, ny});
            }
        }
    }

    // Hazard clusters (plan §4.4): thematic hazard pools become connected
    // pockets on walkable terrain. Trails, entrance/Exit, CaveMouth and
    // PeakTrail cells stay hazard-free; optional hidden rewards may sit in
    // the pockets.
    if (biome != nullptr && !biome->hazards.empty()) {
        const auto hazardEligible = [&area](int x, int y) {
            const auto* cell = area.cell(x, y);
            if (cell == nullptr || !area.reachable(x, y) || !cell->walkable)
                return false;
            if (cell->kind == WildernessCellKind::Path ||
                cell->kind == WildernessCellKind::Exit ||
                cell->kind == WildernessCellKind::CaveMouth ||
                cell->kind == WildernessCellKind::PeakTrail)
                return false;
            if (x == area.entrance.x && y == area.entrance.y) return false;
            return true;
        };
        std::vector<GridPoint> eligible;
        for (int y = 1; y < area.height - 1; ++y)
            for (int x = 1; x < area.width - 1; ++x)
                if (hazardEligible(x, y)) eligible.push_back({x, y});
        const auto addHazard = [](WildernessCell& cell,
                                  const std::string& hazardId,
                                  double intensity) {
            for (auto& hazard : cell.hazards) {
                if (hazard.id != hazardId) continue;
                hazard.intensity = std::max(hazard.intensity, intensity);
                return;
            }
            cell.hazards.push_back({hazardId, intensity});
        };
        std::vector<GridPoint> usedCenters;
        const int clusterCount = std::clamp(
            static_cast<int>(eligible.size() / 650), 1, 4);
        const int dx4[4] = {1, -1, 0, 0};
        const int dy4[4] = {0, 0, 1, -1};
        for (int cluster = 0; cluster < clusterCount && !eligible.empty(); ++cluster) {
            GridPoint center = eligible.front();
            std::uint64_t bestKey = std::numeric_limits<std::uint64_t>::max();
            for (const auto& point : eligible) {
                const std::uint64_t key = mix64(area.seed ^
                    0x5A9E7C1Dull ^
                    (static_cast<std::uint64_t>(cluster) * 0x9E3779B97F4A7C15ull) ^
                    (static_cast<std::uint64_t>(point.x) * 73856093ull) ^
                    (static_cast<std::uint64_t>(point.y) * 19349663ull));
                bool alreadyUsed = false;
                for (const auto& used : usedCenters)
                    if (used.x == point.x && used.y == point.y) {
                        alreadyUsed = true;
                        break;
                    }
                if (!alreadyUsed && key < bestKey) {
                    bestKey = key;
                    center = point;
                }
            }
            if (std::find_if(usedCenters.begin(), usedCenters.end(),
                    [&center](GridPoint p) {
                        return p.x == center.x && p.y == center.y;
                    }) != usedCenters.end())
                break;
            usedCenters.push_back(center);
            const std::string hazardId = biome->hazards[
                static_cast<std::size_t>(mix64(area.seed ^
                    (static_cast<std::uint64_t>(cluster) * 0xD1CE5EEDull)) %
                    biome->hazards.size())];
            if (auto* centerCell = area.cell(center.x, center.y))
                addHazard(*centerCell, hazardId,
                    1.0 + 0.25 * unit(cellHash(area.seed, center.x, center.y,
                        mix64(0xC1A55E7ull ^ static_cast<std::uint64_t>(cluster)))));
            int added = 1;
            std::vector<GridPoint> frontier{center};
            for (std::size_t cursor = 0;
                 cursor < frontier.size() && added < 5; ++cursor) {
                const GridPoint from = frontier[cursor];
                for (int dir = 0; dir < 4 && added < 5; ++dir) {
                    const int nx = from.x + dx4[dir];
                    const int ny = from.y + dy4[dir];
                    if (!hazardEligible(nx, ny)) continue;
                    auto* neighbor = area.cell(nx, ny);
                    if (neighbor == nullptr || !neighbor->hazards.empty()) continue;
                    const double roll = unit(cellHash(area.seed, nx, ny,
                        0x7A115E5ull ^ static_cast<std::uint64_t>(cluster)));
                    if (added > 1 && roll > 0.72) continue;
                    addHazard(*neighbor, hazardId, 0.45 + 0.30 * unit(cellHash(
                        area.seed, nx, ny,
                        0x8A7E4517ull ^ static_cast<std::uint64_t>(cluster))));
                    frontier.push_back({nx, ny});
                    ++added;
                }
            }
        }
    }
    // Hard hazard-free local markers/trails sweep (plan §4.4).
    for (int y = 0; y < area.height; ++y) {
        for (int x = 0; x < area.width; ++x) {
            auto* cell = area.cell(x, y);
            if (cell == nullptr) continue;
            if (cell->kind == WildernessCellKind::Path ||
                cell->kind == WildernessCellKind::Exit ||
                cell->kind == WildernessCellKind::CaveMouth ||
                cell->kind == WildernessCellKind::PeakTrail ||
                (x == area.entrance.x && y == area.entrance.y))
                cell->hazards.clear();
        }
    }

    // Static lair landmarks. Only persistent cleared IDs live in director
    // state; the landmarks themselves always reconstruct deterministically.
    const int lairCount = area.layer == "surface" ? 2 : 1;
    for (int i = 0; i < lairCount; ++i) {
        GridPoint point;
        if (!pickReachableCell(area, mix64(area.seed ^ (0x9000ull + i)), 1,
                               point))
            break;
        WildernessLair lair;
        lair.id = lairIdFor(area.id, i);
        lair.name = i == 0 ? "Bandit Camp" : "Raider Hollow";
        lair.kind = "bandit";
        lair.x = point.x;
        lair.y = point.y;
        area.lairs.push_back(lair);
        if (auto* cell = area.cell(point.x, point.y)) {
            cell->kind = WildernessCellKind::Camp;
            cell->walkable = true;
        }
    }

    // Resources are static terrain-derived nodes with stable IDs. Hidden
    // variants are placed now but stay unclickable/drawn until revealed.
    std::vector<WildernessResourceSeed> seeds = spec.resources;
    if (seeds.empty() && biome != nullptr) {
        for (const auto& itemId : biome->resources)
            seeds.push_back({itemId, 1.0, false});
    }
    if (seeds.empty()) seeds.push_back({"ember_herb", 1.0, false});
    for (std::size_t i = 0; i < seeds.size(); ++i) {
        const auto& seed = seeds[i];
        const int visibleCopies = seed.hidden ? 0 : std::clamp(
            static_cast<int>(std::lround(2.0 * std::max(0.2, seed.abundance))),
            1, 4);
        for (int copy = 0; copy < visibleCopies; ++copy) {
            GridPoint point;
            if (!pickReachableCell(area,
                    mix64(area.seed ^ (0x10000ull + i * 97 + copy)), 1, point))
                break;
            WildernessResourceNode node;
            node.nodeId = resourceNodeId(area.id, point.x, point.y,
                                         seed.itemId);
            node.itemId = seed.itemId;
            node.label = seed.itemId;
            node.kind = seed.hive ? "hive" : resourceKindFor(seed.itemId);
            node.x = point.x;
            node.y = point.y;
            node.hidden = false;
            node.revealChannels = {"divine"};
            node.abundance = seed.abundance;
            node.regrowDays = 1;
            node.toolCategory = seed.toolCategory;
            node.toolTierMin = seed.toolTierMin;
            node.minDivineSense = seed.minDivineSense;
            node.poolId = seed.poolId;
            area.resources.push_back(std::move(node));
        }
    }
    // One hidden node per resource seed (minimum one) makes the scan loop
    // meaningful in every biome without day-dependent identity resampling.
    const std::size_t hiddenCount = std::max<std::size_t>(1, seeds.size());
    for (std::size_t i = 0; i < hiddenCount; ++i) {
            GridPoint point;
            if (!pickReachableCell(area,
                    mix64(area.seed ^ (0x20000ull + i * 53)),
                    1, point, true))
                break;
        const auto& seed = seeds[i % seeds.size()];
        WildernessResourceNode node;
        node.nodeId = resourceNodeId(area.id, point.x, point.y, seed.itemId);
        node.itemId = seed.itemId;
        node.label = seed.itemId;
        node.kind = seed.hive ? "hive" : resourceKindFor(seed.itemId);
        node.x = point.x;
        node.y = point.y;
        node.hidden = true;
        // Only Divine Sense scans in v1. "soul" is reserved for a future
        // third-eye-gated world-detection channel and does nothing yet.
        node.revealChannels = {"divine", "soul"};
        node.detectionDifficulty = 0.35 +
            unit(cellHash(area.seed, point.x, point.y, 0x8888ull)) * 0.35;
        node.revealRadius = 12.0;
        node.regrowDays = 2;
        node.abundance = seed.abundance;
        node.toolCategory = seed.toolCategory;
        node.toolTierMin = seed.toolTierMin;
        node.minDivineSense = seed.minDivineSense;
        node.poolId = seed.poolId;
        area.resources.push_back(std::move(node));
    }
    // Mushroom terrain clusters are real gatherable nodes. They reuse the
    // existing harvest/regrowth persistence under stable terrain-derived IDs
    // and never duplicate a node another resource seed already placed.
    for (int y = 1; y < area.height - 1; ++y) {
        for (int x = 1; x < area.width - 1; ++x) {
            const auto* cell = area.cell(x, y);
            if (cell == nullptr || cell->kind != WildernessCellKind::Mushroom) continue;
            if (!area.reachable(x, y) || !area.walkable(x, y)) continue;
            if (countOccupiedAt(area, x, y) > 0) continue;
            WildernessResourceNode node;
            node.nodeId = resourceNodeId(area.id, x, y, "mushroom");
            node.itemId = "mushroom";
            node.label = "mushroom";
            node.kind = "mushroom";
            node.x = x;
            node.y = y;
            node.hidden = false;
            node.revealChannels = {"divine"};
            node.abundance = 1.0;
            node.regrowDays = 1;
            area.resources.push_back(std::move(node));
        }
    }
    return area;
}

bool WildernessEngine::inBounds(const WildernessArea& area, int x, int y) {
    return x >= 0 && y >= 0 && x < area.width && y < area.height;
}

bool WildernessEngine::path(const WildernessArea& area, GridPoint from,
                            GridPoint to, std::vector<GridPoint>& path,
                            bool avoidHazards, double hazardPathPenalty) {
    return findWeightedGridPath(area.width, area.height, from, to,
        [&area](int x, int y) { return area.walkable(x, y); },
        [&area](int x, int y) {
            const auto* cell = area.cell(x, y);
            return cell != nullptr ? totalHazardIntensity(cell->hazards) : 0.0;
        },
        avoidHazards, hazardPathPenalty, path);
}

} // namespace terra::systems
