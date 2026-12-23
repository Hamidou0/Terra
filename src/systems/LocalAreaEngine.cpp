#include "LocalAreaEngine.h"

#include "systems/WildernessEngine.h"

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
                                    const std::string& parentPeakBiome,
                                    const ItemCatalog* catalog,
                                    const config::BalanceConfig* balance) {
    (void)seed; // Unified areas derive terrain from their stable area identity.
    const auto spec = WildernessEngine::specForLocal(data, townId, worldX,
        worldY, biomeId, layer, parentCaveBiome, parentPeakBiome, catalog, balance);
    const auto area = WildernessEngine::generate(data, spec);
    LocalArea local;
    local.id = area.id;
    local.townId = townId;
    local.worldX = worldX;
    local.worldY = worldY;
    local.biomeId = biomeId;
    local.layer = area.layer;
    local.name = area.name;
    local.width = area.width;
    local.height = area.height;
    local.entrance = area.entrance;
    local.canDescend = area.canDescend;
    local.canClimb = area.canClimb;
    local.caveBiome = area.caveBiome;
    local.peakBiome = area.peakBiome;
    local.cells.assign(static_cast<std::size_t>(local.width) *
        static_cast<std::size_t>(local.height), LocalCell{});
    for (int y = 0; y < local.height; ++y) {
        for (int x = 0; x < local.width; ++x) {
            const auto* source = area.cell(x, y);
            if (source == nullptr) continue;
            LocalCell cell;
            cell.walkable = source->walkable;
            cell.qi = source->qi;
            cell.element = source->element;
            cell.elementWeight = source->elementWeight;
            switch (source->kind) {
            case WildernessCellKind::Grass: cell.kind = LocalCellKind::Grass; break;
            case WildernessCellKind::Path: cell.kind = LocalCellKind::Path; break;
            case WildernessCellKind::Water: cell.kind = LocalCellKind::Water; break;
            case WildernessCellKind::Tree: cell.kind = LocalCellKind::Tree; break;
            case WildernessCellKind::Rock: cell.kind = LocalCellKind::Rock; break;
            case WildernessCellKind::Flower: cell.kind = LocalCellKind::Flower; break;
            case WildernessCellKind::Field: cell.kind = LocalCellKind::Grass; break;
            case WildernessCellKind::Garden: cell.kind = LocalCellKind::Grass; break;
            case WildernessCellKind::Resource: cell.kind = LocalCellKind::Path; break;
            case WildernessCellKind::Hive: cell.kind = LocalCellKind::Path; break;
            case WildernessCellKind::Camp: cell.kind = LocalCellKind::Path; break;
            case WildernessCellKind::Waystation: cell.kind = LocalCellKind::Path; break;
            case WildernessCellKind::Exit: cell.kind = LocalCellKind::Exit; break;
            case WildernessCellKind::Lava: cell.kind = LocalCellKind::Lava; break;
            case WildernessCellKind::CaveFloor: cell.kind = LocalCellKind::CaveFloor; break;
            case WildernessCellKind::Mushroom: cell.kind = LocalCellKind::Mushroom; break;
            case WildernessCellKind::Crystal: cell.kind = LocalCellKind::Crystal; break;
            case WildernessCellKind::Sand: cell.kind = LocalCellKind::Sand; break;
            case WildernessCellKind::Snow: cell.kind = LocalCellKind::Snow; break;
            case WildernessCellKind::Ash: cell.kind = LocalCellKind::Ash; break;
            case WildernessCellKind::Bone: cell.kind = LocalCellKind::Bone; break;
            case WildernessCellKind::Cloud: cell.kind = LocalCellKind::Cloud; break;
            case WildernessCellKind::Ruins: cell.kind = LocalCellKind::Ruins; break;
            case WildernessCellKind::CaveMouth: cell.kind = LocalCellKind::CaveMouth; break;
            case WildernessCellKind::PeakTrail: cell.kind = LocalCellKind::PeakTrail; break;
            }
            *local.cell(x, y) = cell;
        }
    }
    for (const auto& node : area.resources) {
        LocalProp prop;
        prop.nodeId = node.nodeId;
        prop.itemId = node.itemId;
        prop.label = node.label;
        prop.kind = node.kind;
        prop.x = node.x;
        prop.y = node.y;
        prop.hidden = node.hidden;
        local.props.push_back(std::move(prop));
    }
    return local;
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
