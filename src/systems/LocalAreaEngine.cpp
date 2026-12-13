#include "LocalAreaEngine.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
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

LocalCellKind familyKind(const std::string& family, double roll) {
    if (family == "water") {
        if (roll < 0.22) return LocalCellKind::Water;
        if (roll < 0.34) return LocalCellKind::Grass;
        return LocalCellKind::Path;
    }
    if (family == "earth") {
        if (roll < 0.30) return LocalCellKind::Rock;
        if (roll < 0.50) return LocalCellKind::Sand;
        return LocalCellKind::Grass;
    }
    if (family == "sky") {
        if (roll < 0.28) return LocalCellKind::Cloud;
        if (roll < 0.44) return LocalCellKind::Rock;
        return LocalCellKind::Grass;
    }
    if (family == "volcanic") {
        if (roll < 0.20) return LocalCellKind::Lava;
        if (roll < 0.52) return LocalCellKind::Ash;
        return LocalCellKind::Rock;
    }
    if (family == "blight") {
        if (roll < 0.18) return LocalCellKind::Bone;
        if (roll < 0.42) return LocalCellKind::Ash;
        return LocalCellKind::Rock;
    }
    if (family == "arcane") {
        if (roll < 0.16) return LocalCellKind::Crystal;
        if (roll < 0.28) return LocalCellKind::Ruins;
        return LocalCellKind::Grass;
    }
    if (family == "cave") {
        if (roll < 0.16) return LocalCellKind::Water;
        if (roll < 0.34) return LocalCellKind::Crystal;
        if (roll < 0.58) return LocalCellKind::Rock;
        return LocalCellKind::CaveFloor;
    }
    if (family == "peak") {
        if (roll < 0.24) return LocalCellKind::Snow;
        if (roll < 0.48) return LocalCellKind::Rock;
        if (roll < 0.58) return LocalCellKind::Cloud;
        return LocalCellKind::Grass;
    }
    // Verdant.
    if (roll < 0.18) return LocalCellKind::Tree;
    if (roll < 0.26) return LocalCellKind::Mushroom;
    if (roll < 0.36) return LocalCellKind::Grass;
    return LocalCellKind::Path;
}

bool blocksMovement(LocalCellKind kind) {
    return kind == LocalCellKind::Tree || kind == LocalCellKind::Rock ||
        kind == LocalCellKind::Lava || kind == LocalCellKind::Crystal ||
        kind == LocalCellKind::Ruins || kind == LocalCellKind::Bone;
}

const std::string* strongestElement(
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

} // namespace

LocalArea LocalAreaEngine::generate(const registry::GameDataRegistry& data,
                                    const std::string& townId, int worldX,
                                    int worldY, const std::string& biomeId,
                                    const std::string& layer, std::uint64_t seed,
                                    const std::string& parentCaveBiome,
                                    const std::string& parentPeakBiome) {
    LocalArea area;
    area.townId = townId;
    area.worldX = worldX;
    area.worldY = worldY;
    area.biomeId = biomeId;
    area.layer = layer;
    area.id = "local:" + townId + ":" + std::to_string(worldX) + ":" +
        std::to_string(worldY) + ":" + layer;
    const auto* biome = data.biome(biomeId);
    const std::string name = biome != nullptr ? biome->name : "Wilderness";
    area.name = layer == "cave" ? "Cave beneath " + name
        : layer == "peak" ? "Peak above " + name : name;
    area.width = layer == "surface" ? 16 : 14;
    area.height = layer == "surface" ? 11 : 9;
    area.entrance = {area.width / 2, area.height - 2};
    area.canDescend = layer == "surface" && biome != nullptr && biome->caveAccess;
    area.canClimb = layer == "surface" && biome != nullptr && biome->peakAccess;
    area.caveBiome = parentCaveBiome.empty()
        ? (biome != nullptr && !biome->caveBiome.empty()
            ? biome->caveBiome : "crystal_cavern")
        : parentCaveBiome;
    area.peakBiome = parentPeakBiome.empty()
        ? (biome != nullptr && !biome->peakBiome.empty()
            ? biome->peakBiome : "moonlit_summit")
        : parentPeakBiome;

    const std::string family = biome != nullptr ? biome->family : "verdant";
    const double qiMin = biome != nullptr ? biome->qiMinimum : 0.2;
    const double qiMax = biome != nullptr ? biome->qiMaximum : 0.6;
    const std::string* element = biome != nullptr
        ? strongestElement(biome->elements) : nullptr;
    const double elementWeight = element != nullptr
        ? biome->elements.at(*element) : 0.0;

    area.cells.assign(static_cast<std::size_t>(area.width) *
        static_cast<std::size_t>(area.height), LocalCell{});
    for (int y = 0; y < area.height; ++y) {
        for (int x = 0; x < area.width; ++x) {
            const std::uint64_t cellSeed = mix(seed ^
                (static_cast<std::uint64_t>(x) * 73856093ull) ^
                (static_cast<std::uint64_t>(y) * 19349663ull));
            LocalCell cell;
            const bool border = x == 0 || y == 0 || x == area.width - 1 ||
                y == area.height - 1;
            if (border) {
                cell.kind = family == "cave" ? LocalCellKind::Rock
                    : family == "peak" ? LocalCellKind::Rock
                    : LocalCellKind::Tree;
                cell.walkable = false;
            } else {
                cell.kind = familyKind(family, unit(cellSeed));
                cell.walkable = !blocksMovement(cell.kind);
                if (family == "cave" && cell.kind == LocalCellKind::CaveFloor)
                    cell.walkable = true;
                if ((family == "water" || family == "verdant") &&
                    cell.kind == LocalCellKind::Mushroom)
                    cell.walkable = true;
            }
            cell.qi = qiMin + unit(cellSeed ^ 0x1234ull) * (qiMax - qiMin);
            if (element != nullptr) {
                cell.element = *element;
                cell.elementWeight = elementWeight *
                    (0.75 + unit(cellSeed ^ 0x5678ull) * 0.5);
            }
            if (auto* target = area.cell(x, y); target != nullptr) *target = cell;
        }
    }

    // Winding path from the entrance toward the far side.
    int pathX = area.entrance.x;
    for (int y = area.entrance.y; y >= 2; --y) {
        if (auto* cell = area.cell(pathX, y); cell != nullptr) {
            cell->kind = LocalCellKind::Path;
            cell->walkable = true;
        }
        if (y % 3 == 0) {
            pathX += unit(mix(seed ^ static_cast<std::uint64_t>(y))) < 0.5 ? 1 : -1;
            pathX = std::clamp(pathX, 2, area.width - 3);
            if (auto* cell = area.cell(pathX, y); cell != nullptr) {
                cell->kind = LocalCellKind::Path;
                cell->walkable = true;
            }
        }
    }
    if (auto* entrance = area.cell(area.entrance.x, area.entrance.y);
        entrance != nullptr) {
        entrance->kind = LocalCellKind::Exit;
        entrance->walkable = true;
    }
    const int topX = std::clamp(area.entrance.x + 2, 2, area.width - 3);
    for (int y = area.entrance.y - 1; y >= 2; --y) {
        if (auto* cell = area.cell(topX, y); cell != nullptr) {
            cell->kind = LocalCellKind::Path;
            cell->walkable = true;
        }
    }
    if (area.canDescend) {
        if (auto* cell = area.cell(topX, 2); cell != nullptr) {
            cell->kind = LocalCellKind::CaveMouth;
            cell->walkable = true;
        }
    }
    if (area.canClimb) {
        const int peakX = std::clamp(topX + (area.canDescend ? 3 : 0),
            2, area.width - 3);
        for (int x = std::min(topX, peakX); x <= std::max(topX, peakX); ++x) {
            if (auto* cell = area.cell(x, 2); cell != nullptr) {
                cell->kind = LocalCellKind::Path;
                cell->walkable = true;
            }
        }
        if (auto* cell = area.cell(peakX, 2); cell != nullptr) {
            cell->kind = LocalCellKind::PeakTrail;
            cell->walkable = true;
        }
    }

    std::vector<GridPoint> freeCells;
    for (int y = 2; y < area.height - 1; ++y) {
        for (int x = 1; x < area.width - 1; ++x) {
            const auto* cell = area.cell(x, y);
            if (cell == nullptr || !cell->walkable) continue;
            if (cell->kind == LocalCellKind::Exit ||
                cell->kind == LocalCellKind::CaveMouth ||
                cell->kind == LocalCellKind::PeakTrail)
                continue;
            freeCells.push_back({x, y});
        }
    }
    std::sort(freeCells.begin(), freeCells.end(),
        [](const GridPoint& a, const GridPoint& b) {
            return a.y != b.y ? a.y < b.y : a.x < b.x;
        });
    std::vector<char> propTaken(freeCells.size(), 0);
    std::size_t freeIndex = 0;
    if (biome != nullptr) {
        int propOrdinal = 0;
        for (const auto& itemId : biome->resources) {
            if (freeCells.empty()) break;
            std::size_t index = (mix(seed ^
                static_cast<std::uint64_t>(std::hash<std::string>{}(itemId)) ^
                static_cast<std::uint64_t>(propOrdinal) * 0x9E3779B9ull)) %
                freeCells.size();
            for (std::size_t probe = 0; probe < freeCells.size(); ++probe) {
                if (!propTaken[index]) break;
                index = (index + 1) % freeCells.size();
            }
            if (propTaken[index]) break;
            propTaken[index] = 1;
            ++propOrdinal;
            const GridPoint point = freeCells[index];
            LocalProp prop;
            prop.itemId = itemId;
            prop.label = itemId;
            prop.x = point.x;
            prop.y = point.y;
            if (itemId.find("ore") != std::string::npos ||
                itemId.find("crystal") != std::string::npos ||
                itemId == "magicite_core" || itemId == "starforged_ore" ||
                itemId == "slag")
                prop.kind = "mine";
            else if (itemId.find("fish") != std::string::npos ||
                     itemId == "freshwater_pearl")
                prop.kind = "fish";
            else if (itemId == "honey")
                prop.kind = "hive";
            area.props.push_back(std::move(prop));
            if (auto* cell = area.cell(point.x, point.y); cell != nullptr) {
                cell->qi *= 1.25;
                cell->kind = LocalCellKind::Path;
                cell->walkable = true;
            }
        }
    }
    return area;
}

bool LocalAreaEngine::path(const LocalArea& area, GridPoint from, GridPoint to,
                           std::vector<GridPoint>& path) {
    path.clear();
    if (!area.walkable(from.x, from.y) || !area.walkable(to.x, to.y)) return false;
    if (from == to) {
        path.push_back(from);
        return true;
    }
    const int width = area.width;
    std::vector<int> parent(area.cells.size(), -1);
    std::vector<char> seen(area.cells.size(), 0);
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
            if (!area.walkable(nx, ny)) continue;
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
