#include "WildsMapEngine.h"

#include "systems/LootEngine.h"
#include "systems/WildernessEngine.h"

#include <algorithm>
#include <queue>
#include <random>

namespace terra::systems {
namespace {

void setCell(WildsMap& map, int x, int y, WildsCellKind kind, bool walkable) {
    if (auto* cell = map.cell(x, y)) {
        cell->kind = kind;
        cell->walkable = walkable;
    }
}

} // namespace

WildsMap WildsMapEngine::generate(const registry::LocationDefinition& location,
                                  const registry::GameDataRegistry& data) {
    const auto spec = WildernessEngine::specForLocation(location, data);
    const auto area = WildernessEngine::generate(data, spec);
    WildsMap map;
    map.areaId = area.id;
    map.locationId = location.id;
    map.locationKind = location.kind;
    map.width = area.width;
    map.height = area.height;
    map.entrance = area.entrance;
    map.cells.assign(static_cast<std::size_t>(map.width) *
        static_cast<std::size_t>(map.height), WildsCell{});
    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) {
            const auto* source = area.cell(x, y);
            if (source == nullptr) continue;
            WildsCell cell;
            cell.walkable = source->walkable;
            switch (source->kind) {
            case WildernessCellKind::Grass: cell.kind = WildsCellKind::Grass; break;
            case WildernessCellKind::Path: cell.kind = WildsCellKind::Path; break;
            case WildernessCellKind::Water: cell.kind = WildsCellKind::Water; break;
            case WildernessCellKind::Tree: cell.kind = WildsCellKind::Tree; break;
            case WildernessCellKind::Rock: cell.kind = WildsCellKind::Rock; break;
            case WildernessCellKind::Flower: cell.kind = WildsCellKind::Flower; break;
            case WildernessCellKind::Field: cell.kind = WildsCellKind::Field; break;
            case WildernessCellKind::Garden: cell.kind = WildsCellKind::Garden; break;
            case WildernessCellKind::Resource: cell.kind = WildsCellKind::Resource; break;
            case WildernessCellKind::Hive: cell.kind = WildsCellKind::Hive; break;
            case WildernessCellKind::Camp: cell.kind = WildsCellKind::Camp; break;
            case WildernessCellKind::Waystation: cell.kind = WildsCellKind::Waystation; break;
            case WildernessCellKind::Exit: cell.kind = WildsCellKind::Exit; break;
            case WildernessCellKind::Lava: cell.kind = WildsCellKind::Water; break;
            case WildernessCellKind::CaveFloor: cell.kind = WildsCellKind::Grass; break;
            case WildernessCellKind::Mushroom: cell.kind = WildsCellKind::Mushroom; break;
            case WildernessCellKind::Crystal: cell.kind = WildsCellKind::Rock; break;
            case WildernessCellKind::Sand: cell.kind = WildsCellKind::Path; break;
            case WildernessCellKind::Snow: cell.kind = WildsCellKind::Grass; break;
            case WildernessCellKind::Ash: cell.kind = WildsCellKind::Rock; break;
            case WildernessCellKind::Bone: cell.kind = WildsCellKind::Rock; break;
            case WildernessCellKind::Cloud: cell.kind = WildsCellKind::Grass; break;
            case WildernessCellKind::Ruins: cell.kind = WildsCellKind::Rock; break;
            case WildernessCellKind::CaveMouth:
            case WildernessCellKind::PeakTrail:
                cell.kind = WildsCellKind::Path; break;
            }
            *map.cell(x, y) = cell;
        }
    }
    for (const auto& node : area.resources) {
        WildsProp prop;
        prop.nodeId = node.nodeId;
        prop.itemId = node.itemId;
        prop.label = node.label;
        prop.kind = node.kind == "hive" ? WildsCellKind::Hive
            : node.kind == "resource" ? WildsCellKind::Resource
            : WildsCellKind::Resource;
        prop.hive = node.kind == "hive";
        prop.hidden = node.hidden;
        prop.x = node.x;
        prop.y = node.y;
        map.props.push_back(std::move(prop));
    }
    return map;
}

bool WildsMapEngine::path(const WildsMap& map, GridPoint from, GridPoint to,
                          std::vector<GridPoint>& path) {
    if (!map.walkable(from.x, from.y) || !map.walkable(to.x, to.y)) return false;
    const int width = map.width;
    const int height = map.height;
    const auto index = [width](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
            static_cast<std::size_t>(x);
    };
    std::vector<int> parent(static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height), -1);
    std::vector<char> seen(parent.size(), 0);
    std::queue<GridPoint> frontier;
    frontier.push(from);
    seen[index(from.x, from.y)] = 1;
    const int dx[] = {1, -1, 0, 0};
    const int dy[] = {0, 0, 1, -1};
    while (!frontier.empty()) {
        const GridPoint current = frontier.front();
        frontier.pop();
        if (current.x == to.x && current.y == to.y) {
            std::vector<GridPoint> reversed;
            int cursor = static_cast<int>(index(current.x, current.y));
            while (cursor >= 0) {
                reversed.push_back({cursor % width, cursor / width});
                cursor = parent[static_cast<std::size_t>(cursor)];
            }
            path.assign(reversed.rbegin(), reversed.rend());
            return true;
        }
        for (int i = 0; i < 4; ++i) {
            const int nx = current.x + dx[i];
            const int ny = current.y + dy[i];
            if (!map.walkable(nx, ny)) continue;
            const std::size_t next = index(nx, ny);
            if (seen[next]) continue;
            seen[next] = 1;
            parent[next] = static_cast<int>(index(current.x, current.y));
            frontier.push({nx, ny});
        }
    }
    return false;
}

} // namespace terra::systems
