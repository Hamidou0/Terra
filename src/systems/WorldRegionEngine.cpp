#include "WorldRegionEngine.h"

#include "systems/LootEngine.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <random>

namespace terra::systems {
namespace {

std::uint64_t mix(std::uint64_t value) {
    value += 0x9E3779B97F4A7C15ull;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    return value ^ (value >> 31);
}

double unit(std::uint64_t value) {
    return static_cast<double>(mix(value) >> 11) *
        (1.0 / 9007199254740992.0);
}

const registry::TownDefinition* findTown(const registry::GameDataRegistry& data,
                                         const std::string& id) {
    for (const auto& town : data.towns())
        if (town.id == id) return &town;
    return nullptr;
}

const std::string* firstElement(
        const std::unordered_map<std::string, double>& elements) {
    const std::string* best = nullptr;
    double bestWeight = 0.0;
    for (const auto& [element, weight] : elements) {
        if (weight > bestWeight) {
            bestWeight = weight;
            best = &element;
        }
    }
    return best;
}

std::string nearestTown(const registry::GameDataRegistry& data,
                        const std::string& currentTownId, int x, int y) {    std::string best = currentTownId;
    long long bestDistance = std::numeric_limits<long long>::max();
    for (const auto& town : data.towns()) {
        if (town.mapGX < 0 || town.mapGY < 0) continue;
        const long long dx = static_cast<long long>(town.mapGX) - x;
        const long long dy = static_cast<long long>(town.mapGY) - y;
        const long long distance = dx * dx + dy * dy;
        if (distance < bestDistance ||
            (distance == bestDistance && town.id < best)) {
            bestDistance = distance;
            best = town.id;
        }
    }
    return best;
}

} // namespace

std::string WorldRegionEngine::biomeForLocationKind(const std::string& kind) {
    if (kind == "forest") return "old_forest";
    if (kind == "fields") return "river_meadow";
    if (kind == "riverbank") return "reed_marsh";
    if (kind == "garden") return "blossom_grove";
    if (kind == "cliffside") return "mountain_pass";
    if (kind == "peak") return "moonlit_summit";
    if (kind == "spirit_spring") return "moonwell_glade";
    if (kind == "road") return "river_meadow";
    if (kind == "waystation") return "river_meadow";
    return "river_meadow";
}

std::string WorldRegionEngine::localAreaId(const std::string& townId, int x, int y) {
    return "world_cell:" + townId + ":" + std::to_string(x) + ":" +
        std::to_string(y);
}

WorldRegion WorldRegionEngine::build(const registry::GameDataRegistry& data,
                                     const std::string& townId, long long day,
                                     std::uint64_t seed,
                                     const std::vector<WorldCellAnchor>& anchors) {
    WorldRegion region;
    region.townId = townId;
    region.width = 25;
    region.height = 19;
    const auto* homeTown = findTown(data, townId);
    region.townX = homeTown != nullptr ? homeTown->mapGX : 2;
    region.townY = homeTown != nullptr ? homeTown->mapGY : 15;

    std::unordered_map<std::string, const registry::BiomeDefinition*> biomes;
    std::vector<const registry::BiomeDefinition*> palette;
    for (const auto& biome : data.biomes()) {
        biomes[biome.id] = &biome;
        if (biome.layer == "surface") {
            const auto weight = biome.regionWeights.find(townId);
            if (weight != biome.regionWeights.end() && weight->second > 0.0)
                palette.push_back(&biome);
        }
    }
    if (palette.empty()) {
        for (const auto& biome : data.biomes()) {
            if (biome.layer == "surface" && biome.id == "river_meadow")
                palette.push_back(&biome);
        }
    }

    std::unordered_map<int, WorldCellAnchor> anchorAt;
    for (const auto& anchor : anchors) {
        if (anchor.x < 0 || anchor.y < 0 || anchor.x >= region.width ||
            anchor.y >= region.height)
            continue;
        anchorAt[anchor.y * region.width + anchor.x] = anchor;
        if (anchor.kind == "town" && anchor.id == townId) {
            region.townX = anchor.x;
            region.townY = anchor.y;
        }
    }

    region.cells.resize(static_cast<std::size_t>(region.width) *
        static_cast<std::size_t>(region.height));
    for (int y = 0; y < region.height; ++y) {
        for (int x = 0; x < region.width; ++x) {
            WorldCell cell;
            cell.x = x;
            cell.y = y;
            cell.townId = nearestTown(data, townId, x, y);
            cell.inRegion = cell.townId == townId;
            const std::uint64_t cellSeed = mix(seed ^
                (static_cast<std::uint64_t>(x) * 73856093ull) ^
                (static_cast<std::uint64_t>(y) * 19349663ull) ^
                static_cast<std::uint64_t>(day));

            const auto anchorIt = anchorAt.find(y * region.width + x);
            if (anchorIt != anchorAt.end()) {
                const auto& anchor = anchorIt->second;
                cell.locationId = anchor.id;
                if (anchor.kind == "town") {
                    cell.hasTown = true;
                    cell.biomeId = "town";
                    cell.walkable = true;
                    const auto* town = findTown(data, anchor.id);
                    cell.qi = town != nullptr ? town->ambientQi : 0.5;
                    cell.travelMinutes = 10;
                } else {
                    const auto* location = data.location(anchor.id);
                    cell.biomeId = location != nullptr
                        ? biomeForLocationKind(location->kind)
                        : biomeForLocationKind(anchor.kind);
                    cell.walkable = true;
                    cell.qi = location != nullptr ? location->ambientQi : 0.3;
                    if (location != nullptr) {
                        for (const auto& [element, weight] : location->elementalLean)
                            cell.elements[element] += weight;
                        const int minutes = location->travelMinutes > 0
                            ? location->travelMinutes
                            : std::max(10, location->travelHours * 60);
                        cell.travelMinutes = std::clamp(minutes, 10, 120);
                    } else {
                        cell.travelMinutes = 30;
                    }
                }
            } else {
                const registry::BiomeDefinition* chosen = nullptr;
                // Alternating biome patches from the region palette.
                if (x > 0 && unit(cellSeed ^ 0xA5A5A5A5ull) < 0.42) {
                    const auto* left = region.cell(x - 1, y);
                    if (left != nullptr) chosen = biomes.contains(left->biomeId)
                        ? biomes[left->biomeId] : nullptr;
                }
                if (chosen == nullptr && y > 0 &&
                    unit(cellSeed ^ 0x5A5A5A5Aull) < 0.22) {
                    const auto* up = region.cell(x, y - 1);
                    if (up != nullptr) chosen = biomes.contains(up->biomeId)
                        ? biomes[up->biomeId] : nullptr;
                }
                if (chosen == nullptr && !palette.empty()) {
                    double total = 0.0;
                    for (const auto* biome : palette) {
                        double weight = biome->regionWeights.contains(townId)
                            ? biome->regionWeights.at(townId) : 0.0;
                        if (biome->rare) weight *= 0.35;
                        total += weight;
                    }
                    double roll = unit(cellSeed ^ 0xC0FFEEull) * std::max(0.001, total);
                    for (const auto* biome : palette) {
                        double weight = biome->regionWeights.contains(townId)
                            ? biome->regionWeights.at(townId) : 0.0;
                        if (biome->rare) weight *= 0.35;
                        if (roll <= weight) {
                            chosen = biome;
                            break;
                        }
                        roll -= weight;
                    }
                    if (chosen == nullptr) chosen = palette.back();
                }
                if (chosen != nullptr) {
                    cell.biomeId = chosen->id;
                    cell.walkable = chosen->walkable;
                    cell.travelMinutes = chosen->travelMinutes;
                    cell.qi = chosen->qiMinimum +
                        unit(cellSeed ^ 0x1234567ull) *
                            (chosen->qiMaximum - chosen->qiMinimum);
                    // Occasional Qi hotspot.
                    if (unit(cellSeed ^ 0x7654321ull) < 0.06)
                        cell.qi *= 1.35;
                    cell.elements = chosen->elements;
                    cell.caveAccess = chosen->caveAccess;
                    cell.peakAccess = chosen->peakAccess;
                    cell.caveBiome = chosen->caveBiome.empty()
                        ? "crystal_cavern" : chosen->caveBiome;
                    cell.peakBiome = chosen->peakBiome.empty()
                        ? "moonlit_summit" : chosen->peakBiome;
                    if (!chosen->hazards.empty())
                        cell.hazard = chosen->hazards.front();
                }
            }

            if (!cell.elements.empty()) {
                for (auto& [element, weight] : cell.elements) {
                    (void)element;
                    weight *= 0.8 + unit(cellSeed ^ 0xABCABCull) * 0.4;
                }
            }
            const bool isHomeCell = x == region.townX && y == region.townY;
            if (isHomeCell) {
                cell.inRegion = true;
                cell.hasTown = true;
                cell.walkable = true;
                if (cell.biomeId.empty()) cell.biomeId = "town";
            }
            if (cell.inRegion && cell.locationId.empty() && cell.biomeId == "mirror_lake")
                cell.walkable = false;
            if (cell.inRegion && cell.biomeId == "obsidian_caldera")
                cell.walkable = false;

            if (auto* target = region.cell(x, y); target != nullptr) *target = cell;
        }
    }

    // Carve a walkable line from the town to each in-region anchor so authored
    // locations and waystations cannot be cut off by a lake or caldera band.
    const auto carveToTown = [&region](int x, int y) {
        int cx = x;
        int cy = y;
        while (cx != region.townX || cy != region.townY) {
            if (cx < region.townX) ++cx;
            else if (cx > region.townX) --cx;
            else if (cy < region.townY) ++cy;
            else if (cy > region.townY) --cy;
            if (auto* cell = region.cell(cx, cy); cell != nullptr)
                cell->walkable = true;
        }
    };
    for (const auto& [index, anchor] : anchorAt) {
        const int x = index % region.width;
        const int y = index / region.width;
        const auto* cell = region.cell(x, y);
        if (cell == nullptr || !cell->inRegion) continue;
        carveToTown(x, y);
    }
    if (auto* townCell = region.cell(region.townX, region.townY);
        townCell != nullptr) {
        townCell->inRegion = true;
        townCell->hasTown = true;
        townCell->walkable = true;
        if (townCell->biomeId.empty()) townCell->biomeId = "town";
    }

    return region;
}

bool WorldRegionEngine::path(const WorldRegion& region, GridPoint from,
                             GridPoint to, std::vector<GridPoint>& path) {
    path.clear();
    const auto* start = region.cell(from.x, from.y);
    const auto* goal = region.cell(to.x, to.y);
    if (start == nullptr || goal == nullptr || !start->inRegion ||
        !goal->inRegion || !start->walkable || !goal->walkable)
        return false;
    if (from == to) {
        path.push_back(from);
        return true;
    }
    const int width = region.width;
    std::vector<int> parent(region.cells.size(), -1);
    std::vector<char> seen(region.cells.size(), 0);
    const auto indexOf = [width](int x, int y) { return y * width + x; };
    std::deque<GridPoint> queue;
    queue.push_back(from);
    seen[static_cast<std::size_t>(indexOf(from.x, from.y))] = 1;
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    while (!queue.empty()) {
        const GridPoint current = queue.front();
        queue.pop_front();
        if (current == to) break;
        for (int direction = 0; direction < 4; ++direction) {
            const int nx = current.x + dx[direction];
            const int ny = current.y + dy[direction];
            const auto* cell = region.cell(nx, ny);
            if (cell == nullptr || !cell->inRegion || !cell->walkable) continue;
            const int index = indexOf(nx, ny);
            if (seen[static_cast<std::size_t>(index)]) continue;
            seen[static_cast<std::size_t>(index)] = 1;
            parent[static_cast<std::size_t>(index)] =
                indexOf(current.x, current.y);
            queue.push_back({nx, ny});
        }
    }
    const int goalIndex = indexOf(to.x, to.y);
    if (!seen[static_cast<std::size_t>(goalIndex)]) return false;
    GridPoint cursor = to;
    while (!(cursor == from)) {
        path.push_back(cursor);
        const int index = indexOf(cursor.x, cursor.y);
        const int previous = parent[static_cast<std::size_t>(index)];
        if (previous < 0) return false;
        cursor = {previous % width, previous / width};
    }
    path.push_back(from);
    std::reverse(path.begin(), path.end());
    return true;
}

bool WorldRegionEngine::pathAcross(const WorldRegion& region, GridPoint from,
                                   GridPoint to, std::vector<GridPoint>& path) {
    path.clear();
    const auto* start = region.cell(from.x, from.y);
    const auto* goal = region.cell(to.x, to.y);
    if (start == nullptr || goal == nullptr || !start->walkable || !goal->walkable)
        return false;
    if (from == to) {
        path.push_back(from);
        return true;
    }
    const int width = region.width;
    std::vector<int> parent(region.cells.size(), -1);
    std::vector<char> seen(region.cells.size(), 0);
    const auto indexOf = [width](int x, int y) { return y * width + x; };
    std::deque<GridPoint> queue;
    queue.push_back(from);
    seen[static_cast<std::size_t>(indexOf(from.x, from.y))] = 1;
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    while (!queue.empty()) {
        const GridPoint current = queue.front();
        queue.pop_front();
        if (current == to) break;
        for (int direction = 0; direction < 4; ++direction) {
            const int nx = current.x + dx[direction];
            const int ny = current.y + dy[direction];
            const auto* cell = region.cell(nx, ny);
            if (cell == nullptr || !cell->walkable) continue;
            const int index = indexOf(nx, ny);
            if (seen[static_cast<std::size_t>(index)]) continue;
            seen[static_cast<std::size_t>(index)] = 1;
            parent[static_cast<std::size_t>(index)] =
                indexOf(current.x, current.y);
            queue.push_back({nx, ny});
        }
    }
    const int goalIndex = indexOf(to.x, to.y);
    if (!seen[static_cast<std::size_t>(goalIndex)]) return false;
    GridPoint cursor = to;
    while (!(cursor == from)) {
        path.push_back(cursor);
        const int index = indexOf(cursor.x, cursor.y);
        const int previous = parent[static_cast<std::size_t>(index)];
        if (previous < 0) return false;
        cursor = {previous % width, previous / width};
    }
    path.push_back(from);
    std::reverse(path.begin(), path.end());
    return true;
}

} // namespace terra::systems
