#include "WildsMapEngine.h"

#include "systems/LootEngine.h"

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
                                  const registry::GameDataRegistry&) {
    WildsMap map;
    map.locationId = location.id;
    map.locationKind = location.kind;
    if (location.kind == "forest") { map.width = 20; map.height = 14; }
    else if (location.kind == "fields") { map.width = 18; map.height = 12; }
    else if (location.kind == "garden") { map.width = 14; map.height = 10; }
    else if (location.kind == "riverbank") { map.width = 20; map.height = 12; }
    else if (location.kind == "cliffside") { map.width = 18; map.height = 12; }
    else if (location.kind == "peak") { map.width = 16; map.height = 12; }
    else if (location.kind == "spirit_spring") { map.width = 16; map.height = 12; }
    else if (location.kind == "road") { map.width = 20; map.height = 8; }
    else if (location.kind == "waystation") { map.width = 14; map.height = 10; }

    map.cells.assign(static_cast<std::size_t>(map.width) *
        static_cast<std::size_t>(map.height), WildsCell{});
    const int entranceX = map.width / 2;
    const int entranceY = map.height - 2;
    map.entrance = {entranceX, entranceY};

    const std::string seedKey = "wilds|" + location.id + "|" + location.townId;
    std::mt19937_64 rng(LootEngine::seedFor(seedKey, 0, 101));
    const auto chance = [&rng](double probability) {
        return std::uniform_real_distribution<double>(0.0, 1.0)(rng) < probability;
    };

    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) {
            WildsCell cell;
            cell.kind = WildsCellKind::Grass;
            cell.walkable = true;
            if (x == 0 || y == 0 || x == map.width - 1 || y == map.height - 1) {
                cell.kind = location.kind == "cliffside" || location.kind == "peak"
                    ? WildsCellKind::Rock : WildsCellKind::Tree;
                cell.walkable = false;
            } else if (location.kind == "forest" && chance(0.14)) {
                cell.kind = WildsCellKind::Tree;
                cell.walkable = false;
            } else if ((location.kind == "cliffside" || location.kind == "peak") &&
                       chance(0.10)) {
                cell.kind = WildsCellKind::Rock;
                cell.walkable = false;
            } else if ((location.kind == "fields" || location.kind == "garden") &&
                       chance(0.18)) {
                cell.kind = location.kind == "garden"
                    ? WildsCellKind::Garden : WildsCellKind::Field;
            } else if (chance(0.05)) {
                cell.kind = WildsCellKind::Flower;
            }
            *map.cell(x, y) = cell;
        }
    }

    // A winding path from the entrance toward the far side keeps the scene
    // readable and guarantees a connected route.
    int pathX = entranceX;
    for (int y = entranceY; y >= 2; --y) {
        setCell(map, pathX, y, WildsCellKind::Path, true);
        if (y % 3 == 0) {
            pathX += chance(0.5) ? 1 : -1;
            pathX = std::clamp(pathX, 2, map.width - 3);
            setCell(map, pathX, y, WildsCellKind::Path, true);
        }
    }

    if (location.kind == "riverbank") {
        const int riverY = std::max(3, map.height / 2);
        for (int y = riverY; y < riverY + 2; ++y)
            for (int x = 1; x < map.width - 1; ++x)
                setCell(map, x, y, WildsCellKind::Water, false);
        // A narrow ford keeps both banks connected.
        setCell(map, entranceX, riverY, WildsCellKind::Path, true);
        setCell(map, entranceX, riverY + 1, WildsCellKind::Path, true);
        for (int x = entranceX - 2; x <= entranceX + 2; ++x)
            setCell(map, x, riverY - 1, WildsCellKind::Path, true);
    } else if (location.kind == "spirit_spring") {
        const int cx = map.width / 2;
        const int cy = map.height / 2;
        for (int y = cy - 1; y <= cy + 1; ++y)
            for (int x = cx - 2; x <= cx + 2; ++x)
                setCell(map, x, y, WildsCellKind::Water, false);
        setCell(map, cx, cy + 2, WildsCellKind::Path, true);
    }

    setCell(map, entranceX, entranceY, WildsCellKind::Exit, true);
    if (location.kind == "waystation") {
        // Put the waystation building beside the entrance.
        for (int y = entranceY - 2; y <= entranceY - 1; ++y)
            for (int x = entranceX - 2; x <= entranceX + 2; ++x)
                setCell(map, x, y, WildsCellKind::Waystation, false);
    } else if (location.kind == "road") {
        setCell(map, entranceX + 2, entranceY - 2, WildsCellKind::Camp, true);
    }

    // Only place props on cells reachable from the entrance. This keeps every
    // generated scene traversable even when random trees/rocks form pockets.
    std::vector<char> reachable(static_cast<std::size_t>(map.width) *
        static_cast<std::size_t>(map.height), 0);
    {
        std::queue<GridPoint> frontier;
        frontier.push(map.entrance);
        reachable[static_cast<std::size_t>(map.entrance.y) *
            static_cast<std::size_t>(map.width) +
            static_cast<std::size_t>(map.entrance.x)] = 1;
        const int dx[] = {1, -1, 0, 0};
        const int dy[] = {0, 0, 1, -1};
        while (!frontier.empty()) {
            const GridPoint current = frontier.front();
            frontier.pop();
            for (int i = 0; i < 4; ++i) {
                const int nx = current.x + dx[i];
                const int ny = current.y + dy[i];
                if (!map.walkable(nx, ny)) continue;
                const std::size_t next = static_cast<std::size_t>(ny) *
                    static_cast<std::size_t>(map.width) + static_cast<std::size_t>(nx);
                if (reachable[next]) continue;
                reachable[next] = 1;
                frontier.push({nx, ny});
            }
        }
    }

    // Resource nodes are placed deterministically on walkable cells near the
    // path. The player walks to a prop and uses the existing gather/hive verbs.
    std::vector<GridPoint> freeCells;
    for (int y = 2; y < map.height - 1; ++y)
        for (int x = 1; x < map.width - 1; ++x) {
            const std::size_t index = static_cast<std::size_t>(y) *
                static_cast<std::size_t>(map.width) + static_cast<std::size_t>(x);
            if (map.walkable(x, y) && reachable[index] &&
                !(x == entranceX && y == entranceY))
                freeCells.push_back({x, y});
        }
    std::shuffle(freeCells.begin(), freeCells.end(), rng);
    std::size_t freeIndex = 0;
    for (const auto& resource : location.resources) {
        if (freeIndex >= freeCells.size()) break;
        const GridPoint point = freeCells[freeIndex++];
        WildsProp prop;
        prop.itemId = resource.itemId;
        prop.kind = resource.hive ? WildsCellKind::Hive : WildsCellKind::Resource;
        prop.hive = resource.hive;
        prop.x = point.x;
        prop.y = point.y;
        prop.label = resource.itemId;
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
