#include "WorldRegionEngine.h"

#include "systems/LootEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <queue>
#include <random>
#include <stdexcept>
#include <tuple>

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

std::uint64_t hashText(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

std::string pickHazard(const std::vector<std::string>& hazards,
                       std::uint64_t seed) {
    if (hazards.empty()) return {};
    return hazards[static_cast<std::size_t>(mix(seed) % hazards.size())];
}

// Fills independent cell Qi, per-element weights, and deterministic access
// flags from a biome. Qi noise and each element noise use separate salts.
void applyBiomeEnvironment(WorldCell& cell,
                           const registry::BiomeDefinition& biome,
                           std::uint64_t cellSeed) {
    cell.biomeId = biome.id;
    cell.walkable = biome.walkable;
    cell.travelMinutes = biome.travelMinutes;
    cell.qi = biome.qiMinimum + unit(cellSeed ^ 0x1234567ull) *
        std::max(0.0, biome.qiMaximum - biome.qiMinimum);
    if (unit(cellSeed ^ 0x7654321ull) < 0.06) cell.qi *= 1.35;
    cell.elements.clear();
    for (const auto& [elementId, weight] : biome.elements) {
        const std::uint64_t salt = mix(hashText(elementId) ^ 0xE1E3E5E7ull);
        cell.elements[elementId] = weight *
            (0.75 + 0.5 * unit(cellSeed ^ salt));
    }
    cell.caveBiome = biome.caveBiome;
    cell.peakBiome = biome.peakBiome;
    cell.caveAccess = biome.caveAccess && biome.layer == "surface" &&
        unit(cellSeed ^ 0xCA7EACCE55ull) < 0.25;
    cell.peakAccess = biome.peakAccess && biome.layer == "surface" &&
        unit(cellSeed ^ 0x9EA4ACCE55ull) < 0.18;
}

bool findGridPath(int width, std::size_t cellCount, GridPoint from,
                  GridPoint to, const std::vector<char>& allowed,
                  bool avoidHazards, double hazardPathPenalty,
                  const std::vector<double>& hazardIntensity,
                  std::vector<GridPoint>& path) {
    path.clear();
    const int height = width <= 0 ? 0 : static_cast<int>(cellCount) / width;
    if (from.x < 0 || from.y < 0 || to.x < 0 || to.y < 0 ||
        from.x >= width || to.x >= width || from.y >= height || to.y >= height)
        return false;
    const auto indexOf = [width](int x, int y) { return y * width + x; };
    const int fromIndex = indexOf(from.x, from.y);
    const int goalIndex = indexOf(to.x, to.y);
    if (!allowed[static_cast<std::size_t>(fromIndex)] ||
        !allowed[static_cast<std::size_t>(goalIndex)])
        return false;
    if (from == to) {
        path.push_back(from);
        return true;
    }
    std::vector<int> parent(cellCount, -1);
    std::vector<char> seen(cellCount, 0);
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    if (!avoidHazards) {
        std::deque<GridPoint> queue;
        queue.push_back(from);
        seen[static_cast<std::size_t>(fromIndex)] = 1;
        while (!queue.empty()) {
            const GridPoint current = queue.front();
            queue.pop_front();
            if (current == to) break;
            for (int direction = 0; direction < 4; ++direction) {
                const int nx = current.x + dx[direction];
                const int ny = current.y + dy[direction];
                if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
                const int index = indexOf(nx, ny);
                if (!allowed[static_cast<std::size_t>(index)] ||
                    seen[static_cast<std::size_t>(index)])
                    continue;
                seen[static_cast<std::size_t>(index)] = 1;
                parent[static_cast<std::size_t>(index)] =
                    indexOf(current.x, current.y);
                queue.push_back({nx, ny});
            }
        }
    } else {
        const double infinity = std::numeric_limits<double>::infinity();
        std::vector<double> distance(cellCount, infinity);
        using Entry = std::pair<double, int>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
        distance[static_cast<std::size_t>(fromIndex)] = 0.0;
        open.push({0.0, fromIndex});
        while (!open.empty()) {
            const auto [cost, currentIndex] = open.top();
            open.pop();
            if (cost > distance[static_cast<std::size_t>(currentIndex)] + 1.0e-12)
                continue;
            if (currentIndex == goalIndex) break;
            const GridPoint current{currentIndex % width, currentIndex / width};
            for (int direction = 0; direction < 4; ++direction) {
                const int nx = current.x + dx[direction];
                const int ny = current.y + dy[direction];
                if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
                const int index = indexOf(nx, ny);
                if (!allowed[static_cast<std::size_t>(index)]) continue;
                const double hazard = index < static_cast<int>(hazardIntensity.size())
                    ? std::max(0.0, hazardIntensity[static_cast<std::size_t>(index)])
                    : 0.0;
                const double stepCost = 1.0 + hazardPathPenalty * hazard;
                const double candidate = cost + stepCost;
                if (candidate + 1.0e-12 >=
                    distance[static_cast<std::size_t>(index)])
                    continue;
                distance[static_cast<std::size_t>(index)] = candidate;
                parent[static_cast<std::size_t>(index)] = currentIndex;
                open.push({candidate, index});
            }
        }
        if (!std::isfinite(distance[static_cast<std::size_t>(goalIndex)]))
            return false;
    }
    if (!seen[static_cast<std::size_t>(goalIndex)] && !avoidHazards) return false;
    if (avoidHazards && parent[static_cast<std::size_t>(goalIndex)] < 0 &&
        goalIndex != fromIndex)
        return false;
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
    const auto traceBuild = [&townId](const char* stage) {
        if (std::getenv("TERRA_TRACE_BUILD") != nullptr)
            std::fprintf(stderr, "[build %s] %s\n", townId.c_str(), stage);
    };
    traceBuild("start");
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
    // Stable palette ordering makes coverage conversion deterministic.
    std::sort(palette.begin(), palette.end(),
        [](const auto* a, const auto* b) { return a->id < b->id; });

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
    // Reserved cells are anchors, town cells, carved corridors, and the
    // guaranteed coverage cells. They never receive active hazards.
    std::vector<char> reserved(region.cells.size(), 0);
    std::vector<char> hazardExcluded(region.cells.size(), 0);
    const auto indexOf = [&region](int x, int y) {
        return y * region.width + x;
    };
    const auto cellSeedFor = [seed, day](int x, int y) {
        return mix(seed ^
            (static_cast<std::uint64_t>(x) * 73856093ull) ^
            (static_cast<std::uint64_t>(y) * 19349663ull) ^
            static_cast<std::uint64_t>(day));
    };

    for (int y = 0; y < region.height; ++y) {
        for (int x = 0; x < region.width; ++x) {
            WorldCell cell;
            cell.x = x;
            cell.y = y;
            cell.townId = nearestTown(data, townId, x, y);
            cell.inRegion = cell.townId == townId;
            const std::uint64_t cellSeed = cellSeedFor(x, y);

            const auto anchorIt = anchorAt.find(y * region.width + x);
            if (anchorIt != anchorAt.end()) {
                const auto& anchor = anchorIt->second;
                cell.locationId = anchor.id;
                reserved[static_cast<std::size_t>(indexOf(x, y))] = 1;
                hazardExcluded[static_cast<std::size_t>(indexOf(x, y))] = 1;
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
                        if (!location->elementalLean.empty()) {
                            for (const auto& [element, weight] : location->elementalLean)
                                cell.elements[element] += weight;
                        } else if (const auto* anchorBiome = data.biome(cell.biomeId)) {
                            // Independent per-cell noise for the underlying biome.
                            std::uint64_t biomeSeed = mix(cellSeed ^
                                hashText(cell.biomeId) ^ 0xA11C0Eull);
                            for (const auto& [element, weight] : anchorBiome->elements) {
                                const std::uint64_t salt = mix(hashText(element) ^
                                    0xE1E3E5E7ull);
                                cell.elements[element] = weight *
                                    (0.75 + 0.5 * unit(biomeSeed ^ salt));
                            }
                        }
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
                if (chosen != nullptr)
                    applyBiomeEnvironment(cell, *chosen, cellSeed);
            }

            const bool isHomeCell = x == region.townX && y == region.townY;
            if (isHomeCell) {
                cell.inRegion = true;
                cell.hasTown = true;
                cell.walkable = true;
                if (cell.biomeId.empty()) cell.biomeId = "town";
                reserved[static_cast<std::size_t>(indexOf(x, y))] = 1;
                hazardExcluded[static_cast<std::size_t>(indexOf(x, y))] = 1;
            }
            // Legacy blanket-unwalkable mirror_lake/obsidian_caldera cells
            // stay unwalkable until the coverage pass turns one into a
            // walkable shore/rim entrance cell.
            if (cell.inRegion && cell.locationId.empty() &&
                (cell.biomeId == "mirror_lake" ||
                 cell.biomeId == "obsidian_caldera"))
                cell.walkable = false;

            if (auto* target = region.cell(x, y); target != nullptr) *target = cell;
        }
    }

    // Carve a walkable corridor from the town to each in-region anchor and
    // mark the corridor cells hazard-free.
    const auto carveToTown = [&region, &reserved, &hazardExcluded,
                              &indexOf](int x, int y) {
        int cx = x;
        int cy = y;
        while (cx != region.townX || cy != region.townY) {
            if (cx < region.townX) ++cx;
            else if (cx > region.townX) --cx;
            else if (cy < region.townY) ++cy;
            else if (cy > region.townY) --cy;
            if (auto* cell = region.cell(cx, cy); cell != nullptr) {
                cell->walkable = true;
                reserved[static_cast<std::size_t>(indexOf(cx, cy))] = 1;
                hazardExcluded[static_cast<std::size_t>(indexOf(cx, cy))] = 1;
            }
        }
    };
    for (const auto& [index, anchor] : anchorAt) {
        (void)index;
        const int x = anchor.x;
        const int y = anchor.y;
        const auto* cell = region.cell(x, y);
        if (cell == nullptr || !cell->inRegion) continue;
        carveToTown(x, y);
    }
    if (auto* townCell = region.cell(region.townX, region.townY);
        townCell != nullptr) {
        townCell->inRegion = true;
        townCell->hasTown = true;
        townCell->walkable = true;
        townCell->hazards.clear();
        if (townCell->biomeId.empty()) townCell->biomeId = "town";
        reserved[static_cast<std::size_t>(indexOf(region.townX, region.townY))] = 1;
        hazardExcluded[static_cast<std::size_t>(
            indexOf(region.townX, region.townY))] = 1;
    }

    traceBuild("base cells done");
    // Deterministic palette coverage pass (plan §5.6): every palette biome
    // appears at least once in-region and is walkable/enterable. Runs after
    // anchors/corridors and before hazard clusters.
    std::vector<char> coverage(region.cells.size(), 0);
    std::vector<char> converted(region.cells.size(), 0);
    const auto rankFor = [seed, &townId](const char* tag, const std::string& biomeId,
                                         int x, int y) {
        return mix(seed ^ hashText(tag) ^ hashText(townId) ^
            hashText(biomeId) ^
            (static_cast<std::uint64_t>(x) * 73856093ull) ^
            (static_cast<std::uint64_t>(y) * 19349663ull));
    };
    for (const auto* biome : palette) {
        const std::string& biomeId = biome->id;
        if (biome->layer != "surface") continue;
        // Collect in-region cells of this biome and whether any is walkable.
        bool anyPresent = false;
        bool anyWalkable = false;
        long long bestExistingRank = std::numeric_limits<long long>::max();
        GridPoint existingCell{-1, -1};
        for (int y = 0; y < region.height; ++y) {
            for (int x = 0; x < region.width; ++x) {
                const auto* cell = region.cell(x, y);
                if (cell == nullptr || !cell->inRegion || cell->biomeId != biomeId)
                    continue;
                anyPresent = true;
                if (cell->walkable && cell->locationId.empty()) {
                    anyWalkable = true;
                    continue;
                }
                if (reserved[static_cast<std::size_t>(indexOf(x, y))]) {
                    // A location/town anchor keeps its identity; do not convert it.
                    continue;
                }
                const auto rank = static_cast<long long>(
                    rankFor("coverage-existing", biomeId, x, y) & 0x7FFFFFFFFFFFFFFFull);
                if (rank < bestExistingRank) {
                    bestExistingRank = rank;
                    existingCell = {x, y};
                }
            }
        }
        GridPoint coverageCell{-1, -1};
        bool convertedCell = false;
        if (anyPresent && anyWalkable) {
            // Already guaranteed; choose the deterministic existing walkable
            // cell as the coverage cell (hazard-free).
            long long bestRank = std::numeric_limits<long long>::max();
            for (int y = 0; y < region.height; ++y) {
                for (int x = 0; x < region.width; ++x) {
                    const auto* cell = region.cell(x, y);
                    if (cell == nullptr || !cell->inRegion ||
                        cell->biomeId != biomeId || !cell->walkable ||
                        !cell->locationId.empty() ||
                        reserved[static_cast<std::size_t>(indexOf(x, y))])
                        continue;
                    const auto rank = static_cast<long long>(
                        rankFor("coverage-walkable", biomeId, x, y) & 0x7FFFFFFFFFFFFFFFull);
                    if (rank < bestRank) {
                        bestRank = rank;
                        coverageCell = {x, y};
                    }
                }
            }
            if (coverageCell.x < 0) {
                // Existing walkable cell was an anchor/corridor cell; use it
                // only for presence, then set access on a non-reserved cell.
                for (int y = 0; y < region.height && coverageCell.x < 0; ++y)
                    for (int x = 0; x < region.width && coverageCell.x < 0; ++x) {
                        const auto* cell = region.cell(x, y);
                        if (cell != nullptr && cell->inRegion &&
                            cell->biomeId == biomeId && cell->walkable)
                            coverageCell = {x, y};
                    }
            }
        } else if (anyPresent && existingCell.x >= 0) {
            // Present but unwalkable (legacy mirror_lake/obsidian_caldera):
            // make the deterministic rim cell walkable and enterable.
            coverageCell = existingCell;
            auto* cell = region.cell(coverageCell.x, coverageCell.y);
            cell->walkable = true;
        } else {
            // Missing from the palette roll: convert one eligible in-region
            // non-anchor, non-corridor cell deterministically.
            long long bestRank = std::numeric_limits<long long>::max();
            for (int y = 0; y < region.height; ++y) {
                for (int x = 0; x < region.width; ++x) {
                    const auto* cell = region.cell(x, y);
                    const auto idx = static_cast<std::size_t>(indexOf(x, y));
                    if (cell == nullptr || !cell->inRegion || reserved[idx] ||
                        converted[idx] || cell->hasTown || !cell->locationId.empty() ||
                        cell->biomeId == "town")
                        continue;
                    const auto rank = static_cast<long long>(
                        rankFor("coverage-convert", biomeId, x, y) & 0x7FFFFFFFFFFFFFFFull);
                    if (rank < bestRank) {
                        bestRank = rank;
                        coverageCell = {x, y};
                    }
                }
            }
            if (coverageCell.x < 0) {
                int eligibleCount = 0;
                for (const auto& cell : region.cells)
                    if (cell.inRegion) ++eligibleCount;
                std::fprintf(stderr,
                    "COVERAGE FAIL town=%s biome=%s inRegion=%d palette=%zu reserved=%zu\n",
                    townId.c_str(), biomeId.c_str(), eligibleCount,
                    palette.size(), static_cast<std::size_t>(std::count(reserved.begin(), reserved.end(), 1)));
                throw std::runtime_error("Biome coverage failed (no eligible cell) for " +
                    townId + "/" + biomeId);
            }
            auto* cell = region.cell(coverageCell.x, coverageCell.y);
            applyBiomeEnvironment(*cell, *biome, cellSeedFor(coverageCell.x, coverageCell.y));
            cell->walkable = true;
            cell->locationId.clear();
            cell->hasTown = false;
            cell->hazards.clear();
            converted[static_cast<std::size_t>(
                indexOf(coverageCell.x, coverageCell.y))] = 1;
            convertedCell = true;
        }
        if (coverageCell.x < 0) {
            throw std::runtime_error("Biome coverage failed for " +
                townId + "/" + biomeId);
        }
        const auto coverageIndex = static_cast<std::size_t>(
            indexOf(coverageCell.x, coverageCell.y));
        coverage[coverageIndex] = 1;
        hazardExcluded[coverageIndex] = 1;
        auto* covered = region.cell(coverageCell.x, coverageCell.y);
        covered->hazards.clear();
        covered->walkable = true;
        if (convertedCell) {
            // Conversion already refreshed every derived field; corridor
            // carving below guarantees reachability without changing biome.
        }
        // Carve a short safe spur from the coverage cell to the nearest
        // existing walkable cell so it can be entered from the corridor net.
        int sx = coverageCell.x;
        int sy = coverageCell.y;
        int guard = 0;
        while (guard++ < region.width + region.height) {
            bool adjacentWalkable = false;
            const int dx[4] = {1, -1, 0, 0};
            const int dy[4] = {0, 0, 1, -1};
            for (int dir = 0; dir < 4; ++dir) {
                const int nx = sx + dx[dir];
                const int ny = sy + dy[dir];
                const auto* neighbor = region.cell(nx, ny);
                if (neighbor != nullptr && neighbor->inRegion &&
                    neighbor->walkable) {
                    adjacentWalkable = true;
                    break;
                }
            }
            if (adjacentWalkable) break;
            if (sx < region.townX) ++sx;
            else if (sx > region.townX) --sx;
            else if (sy < region.townY) ++sy;
            else if (sy > region.townY) --sy;
            if (auto* cell = region.cell(sx, sy); cell != nullptr) {
                cell->walkable = true;
                if (cell->biomeId != biomeId && !cell->hasTown &&
                    cell->locationId.empty()) {
                    reserved[static_cast<std::size_t>(indexOf(sx, sy))] = 1;
                    hazardExcluded[static_cast<std::size_t>(indexOf(sx, sy))] = 1;
                }
            }
        }
    }

    traceBuild("coverage done");
    // Guarantee at least one cave/peak access cell for every linked palette
    // parent. Other cells keep deterministic per-cell access from generation.
    for (const auto* biome : palette) {
        if (biome->layer != "surface") continue;
        const bool needsCave = biome->caveAccess && !biome->caveBiome.empty();
        const bool needsPeak = biome->peakAccess && !biome->peakBiome.empty();
        if (!needsCave && !needsPeak) continue;
        WorldCell* best = nullptr;
        long long bestRank = std::numeric_limits<long long>::max();
        for (int y = 0; y < region.height; ++y) {
            for (int x = 0; x < region.width; ++x) {
                auto* cell = region.cell(x, y);
                if (cell == nullptr || !cell->inRegion ||
                    cell->biomeId != biome->id || !cell->walkable ||
                    cell->hasTown || cell->biomeId == "town")
                    continue;
                const auto idx = static_cast<std::size_t>(indexOf(x, y));
                // Prefer non-corridor/coverage cells, then any walkable cell.
                constexpr long long kNonReservedBonus = (1LL << 62);
                const long long penalty = reserved[idx] ? 0 : kNonReservedBonus;
                const auto rank = static_cast<long long>(
                    rankFor("access-guarantee", biome->id, x, y) &
                    0x3FFFFFFFFFFFFFFFull);
                const long long score = penalty | rank;
                if (score < bestRank) {
                    bestRank = score;
                    best = cell;
                }
            }
        }
        if (best == nullptr) {
            throw std::runtime_error("Access coverage failed for " +
                townId + "/" + biome->id);
        }
        if (needsCave) {
            best->caveAccess = true;
            best->caveBiome = biome->caveBiome;
        }
        if (needsPeak) {
            best->peakAccess = true;
            best->peakBiome = biome->peakBiome;
        }
    }

    traceBuild("access done");
    // Hazard clusters: guaranteed cluster per hazard-bearing palette biome
    // with an eligible cell, plus seeded pockets. Hazard-free anchors,
    // corridors, coverage cells, and trails are excluded unconditionally.
    const auto addHazard = [&region](WorldCell& cell, const std::string& hazardId,
                                     double intensity) {
        if (hazardId.empty() || intensity <= 0.0) return;
        for (auto& hazard : cell.hazards) {
            if (hazard.id != hazardId) continue;
            hazard.intensity = std::max(hazard.intensity, intensity);
            return;
        }
        cell.hazards.push_back({hazardId, intensity});
    };
    const auto eligibleForHazard = [&region, &reserved, &hazardExcluded,
                                    &indexOf](int x, int y) {
        const auto* cell = region.cell(x, y);
        if (cell == nullptr || !cell->inRegion || cell->biomeId == "town")
            return false;
        if (cell->hasTown || !cell->locationId.empty()) return false;
        const auto idx = static_cast<std::size_t>(indexOf(x, y));
        return !reserved[idx] && !hazardExcluded[idx];
    };
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    const int dx8[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    const int dy8[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    for (const auto* biome : palette) {
        if (biome->layer != "surface" || biome->hazards.empty()) continue;
        GridPoint center{-1, -1};
        long long bestRank = std::numeric_limits<long long>::max();
        for (int y = 0; y < region.height; ++y) {
            for (int x = 0; x < region.width; ++x) {
                if (!eligibleForHazard(x, y)) continue;
                const auto* cell = region.cell(x, y);
                if (cell == nullptr || cell->biomeId != biome->id) continue;
                const auto rank = static_cast<long long>(
                    rankFor("hazard-cluster", biome->id, x, y) &
                    0x7FFFFFFFFFFFFFFFull);
                if (rank < bestRank) {
                    bestRank = rank;
                    center = {x, y};
                }
            }
        }
        if (center.x < 0) continue;
        const std::uint64_t centerSeed = cellSeedFor(center.x, center.y);
        const std::string hazardId = pickHazard(biome->hazards,
            centerSeed ^ hashText(biome->id));
        const double centerIntensity = 1.0 + 0.15 *
            unit(centerSeed ^ 0xC1A55ull);
        addHazard(*region.cell(center.x, center.y), hazardId, centerIntensity);
        // Grow a connected 2-5 cell cluster within the same biome.
        int added = 1;
        for (int dir = 0; dir < 8 && added < 5; ++dir) {
            const int nx = center.x + dx8[dir];
            const int ny = center.y + dy8[dir];
            if (!eligibleForHazard(nx, ny)) continue;
            auto* neighbor = region.cell(nx, ny);
            if (neighbor == nullptr || neighbor->biomeId != biome->id) continue;
            const double roll = unit(cellSeedFor(nx, ny) ^
                hashText(biome->id) ^ 0xC1057E2ull);
            if (roll > 0.72 && added > 1) continue;
            addHazard(*neighbor, hazardId, 0.45 + 0.25 *
                unit(cellSeedFor(nx, ny) ^ 0x1A7E4517ull));
            ++added;
        }
    }
    // Secondary seeded pockets and scattered fumes away from clusters.
    for (int y = 0; y < region.height; ++y) {
        for (int x = 0; x < region.width; ++x) {
            if (!eligibleForHazard(x, y)) continue;
            auto* cell = region.cell(x, y);
            if (cell == nullptr || cell->biomeId == "town") continue;
            const auto* biome = biomes.contains(cell->biomeId)
                ? biomes[cell->biomeId] : nullptr;
            if (biome == nullptr || biome->hazards.empty()) continue;
            const std::uint64_t cellSeed = cellSeedFor(x, y);
            if (unit(cellSeed ^ 0x9A7A4B0Cull) < 0.035) {
                const std::string hazardId = pickHazard(biome->hazards,
                    cellSeed ^ hashText(biome->id) ^ 0x5CA77E2ull);
                addHazard(*cell, hazardId, 0.35 + 0.35 *
                    unit(cellSeed ^ 0x7A115E5ull));
            }
        }
    }

    traceBuild("hazards done");
    // Final safety sweep: every excluded cell is hazard-free.
    for (int y = 0; y < region.height; ++y) {
        for (int x = 0; x < region.width; ++x) {
            const auto idx = static_cast<std::size_t>(indexOf(x, y));
            auto* cell = region.cell(x, y);
            if (cell == nullptr) continue;
            if (reserved[idx] || hazardExcluded[idx] || cell->hasTown ||
                !cell->locationId.empty() || cell->biomeId == "town")
                cell->hazards.clear();
        }
    }

    traceBuild("return");
    return region;
}

bool WorldRegionEngine::path(const WorldRegion& region, GridPoint from,
                             GridPoint to, std::vector<GridPoint>& path,
                             bool avoidHazards, double hazardPathPenalty) {
    const auto* startCell = region.cell(from.x, from.y);
    const auto* goalCell = region.cell(to.x, to.y);
    if (startCell == nullptr || goalCell == nullptr || !startCell->inRegion ||
        !goalCell->inRegion || !startCell->walkable || !goalCell->walkable) {
        path.clear();
        return false;
    }
    std::vector<char> allowed(region.cells.size(), 0);
    std::vector<double> hazardIntensity(region.cells.size(), 0.0);
    for (std::size_t i = 0; i < region.cells.size(); ++i) {
        const auto& cell = region.cells[i];
        allowed[i] = cell.inRegion && cell.walkable ? 1 : 0;
        hazardIntensity[i] = totalHazardIntensity(cell.hazards);
    }
    return findGridPath(region.width, region.cells.size(), from, to, allowed,
        avoidHazards, hazardPathPenalty, hazardIntensity, path);
}

bool WorldRegionEngine::pathAcross(const WorldRegion& region, GridPoint from,
                                   GridPoint to, std::vector<GridPoint>& path,
                                   bool avoidHazards, double hazardPathPenalty) {
    const auto* startCell = region.cell(from.x, from.y);
    const auto* goalCell = region.cell(to.x, to.y);
    if (startCell == nullptr || goalCell == nullptr || !startCell->walkable ||
        !goalCell->walkable) {
        path.clear();
        return false;
    }
    std::vector<char> allowed(region.cells.size(), 0);
    std::vector<double> hazardIntensity(region.cells.size(), 0.0);
    for (std::size_t i = 0; i < region.cells.size(); ++i) {
        const auto& cell = region.cells[i];
        allowed[i] = cell.walkable ? 1 : 0;
        hazardIntensity[i] = totalHazardIntensity(cell.hazards);
    }
    return findGridPath(region.width, region.cells.size(), from, to, allowed,
        avoidHazards, hazardPathPenalty, hazardIntensity, path);
}

} // namespace terra::systems
