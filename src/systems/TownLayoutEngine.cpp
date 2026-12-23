#include "systems/TownLayoutEngine.h"

#include "systems/TownMapEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <unordered_set>
#include <utility>

namespace terra::systems {
namespace {

enum class PlaceClass { Major, Residence, Farm, Special };

bool containsText(const std::string& text, const char* needle) {
    return text.find(needle) != std::string::npos;
}

PlaceClass classify(const registry::TownBuildingDefinition& building) {
    if (containsText(building.id, "shrine") || containsText(building.buildingId, "shrine"))
        return PlaceClass::Special;
    if (building.serviceType == "farm") return PlaceClass::Farm;
    if (building.serviceType == "residence" || building.serviceType == "property_lot")
        return PlaceClass::Residence;
    return PlaceClass::Major;
}

std::pair<int, int> footprintFor(const registry::TownDefinition& town,
                                 const registry::TownBuildingDefinition& building,
                                 PlaceClass cls) {
    core::SeededRng rng(stableSeed(town.id + "|" + building.id));
    if (cls == PlaceClass::Residence) return {rng.rangeInt(2, 3), 2};
    if (cls == PlaceClass::Farm) return {4, 2};
    if (cls == PlaceClass::Special) return {3, 2};
    if (building.serviceType == "town_hall" || building.serviceType == "mission_hall" ||
        building.serviceType == "organization_hall" ||
        building.serviceType == "training_arena")
        return {rng.rangeInt(4, 5), 3};
    return {3, 2};
}

std::vector<std::pair<int, int>> sizeLadder(const std::string& tierId) {
    if (tierId == "mortal_village")
        return {{24, 17}, {26, 18}, {28, 20}, {30, 22}, {32, 23}, {34, 24}};
    if (tierId == "small_town")
        return {{28, 20}, {30, 22}, {32, 23}, {34, 24}, {36, 26}};
    return {{34, 24}, {36, 26}, {38, 27}, {40, 28}};
}

std::pair<int, int> plazaSizeFor(const std::string& tierId) {
    if (tierId == "mortal_village") return {3, 2};
    if (tierId == "small_town") return {3, 3};
    return {5, 3};
}

int tierLoopsFor(const std::string& tierId) {
    if (tierId == "mortal_village") return 1;
    if (tierId == "small_town") return 2;
    return 3;
}

// Canonical orthogonal door candidates for a rect, south midpoint first
// (mirrors TownMapEngine::buildingDoorCells).
std::vector<GridPoint> doorCandidates(const LayoutRect& rect) {
    std::vector<GridPoint> cells;
    const auto add = [&cells](int x, int y) {
        const GridPoint point{x, y};
        if (std::find(cells.begin(), cells.end(), point) == cells.end())
            cells.push_back(point);
    };
    const int midX = rect.x + rect.w / 2;
    const int midY = rect.y + rect.h / 2;
    for (int d = 0; d < rect.w; ++d) {
        if (midX - d >= rect.x) add(midX - d, rect.y + rect.h);
        if (d > 0 && midX + d < rect.x + rect.w) add(midX + d, rect.y + rect.h);
    }
    add(rect.x + rect.w, midY);
    add(rect.x - 1, midY);
    for (int d = 0; d < rect.w; ++d) {
        if (midX - d >= rect.x) add(midX - d, rect.y - 1);
        if (d > 0 && midX + d < rect.x + rect.w) add(midX + d, rect.y - 1);
    }
    for (int x = rect.x; x < rect.x + rect.w; ++x) {
        add(x, rect.y - 1);
        add(x, rect.y + rect.h);
    }
    for (int y = rect.y; y < rect.y + rect.h; ++y) {
        add(rect.x - 1, y);
        add(rect.x + rect.w, y);
    }
    return cells;
}

struct Placed {
    int index{-1};
    PlaceClass cls{PlaceClass::Major};
    LayoutRect rect;
};

constexpr std::uint16_t kBlocked = kLayoutBlockedMask;
constexpr std::uint16_t kNeverBuild =
    layoutFlag(LayoutFlag::Road) | layoutFlag(LayoutFlag::Plaza) |
    layoutFlag(LayoutFlag::Gate) | layoutFlag(LayoutFlag::Water) |
    layoutFlag(LayoutFlag::Building) | layoutFlag(LayoutFlag::Reserved);

bool cellsFree(const LayoutGrid& grid, const LayoutRect& rect) {
    for (int y = rect.y; y < rect.y + rect.h; ++y)
        for (int x = rect.x; x < rect.x + rect.w; ++x)
            if ((grid.at(x, y) & kNeverBuild) != 0) return false;
    return true;
}

bool gapsOk(const LayoutRect& rect, const std::vector<Placed>& placed, int gapTier) {
    for (const auto& other : placed)
        if (rectCellGap(rect, other.rect) < gapTier) return false;
    return true;
}

int rectMinField(const LayoutRect& rect, const std::vector<int>& field,
                 const LayoutGrid& grid) {
    int best = 99;
    for (int y = rect.y; y < rect.y + rect.h; ++y)
        for (int x = rect.x; x < rect.x + rect.w; ++x) {
            if (!grid.inBounds(x, y)) continue;
            const int v = field[static_cast<std::size_t>(grid.index(x, y))];
            if (v >= 0) best = std::min(best, v);
        }
    return best;
}

// Minimum field value over the one-cell ring around the rect ( orthogonal
// and diagonal neighbors), 99 when no ring cell is reachable.
int ringMinField(const LayoutRect& rect, const std::vector<int>& field,
                 const LayoutGrid& grid) {
    int best = 99;
    for (int y = rect.y - 1; y <= rect.y + rect.h; ++y) {
        for (int x = rect.x - 1; x <= rect.x + rect.w; ++x) {
            if (x >= rect.x && x < rect.x + rect.w && y >= rect.y &&
                y < rect.y + rect.h)
                continue;
            if (!grid.inBounds(x, y)) continue;
            const int v = field[static_cast<std::size_t>(grid.index(x, y))];
            if (v >= 0) best = std::min(best, v);
        }
    }
    return best;
}

float bandPenalty(int dist, int lo, int hi) {
    if (dist < lo) return static_cast<float>((lo - dist) * 10);
    if (dist > hi) return static_cast<float>((dist - hi) * 10);
    return 0.0f;
}

float candidateJitter(const std::string& townId, const std::string& buildingId,
                      const LayoutRect& rect) {
    const std::uint64_t h = stableSeed(townId + "|" + buildingId + "|" +
                                       std::to_string(rect.x) + "|" +
                                       std::to_string(rect.y));
    return static_cast<float>(h % 1000u) / 2000.0f;
}

// Sort indices by footprint area descending; shuffle within equal-area runs.
std::vector<int> placementOrder(const std::vector<int>& indices,
                                const std::vector<std::pair<int, int>>& footprints,
                                core::SeededRng& rng) {
    std::vector<int> order = indices;
    std::stable_sort(order.begin(), order.end(), [&footprints](int a, int b) {
        const int areaA = footprints[static_cast<std::size_t>(a)].first *
            footprints[static_cast<std::size_t>(a)].second;
        const int areaB = footprints[static_cast<std::size_t>(b)].first *
            footprints[static_cast<std::size_t>(b)].second;
        return areaA > areaB;
    });
    for (std::size_t begin = 0; begin < order.size();) {
        std::size_t end = begin + 1;
        const auto areaOf = [&footprints](int idx) {
            return footprints[static_cast<std::size_t>(idx)].first *
                footprints[static_cast<std::size_t>(idx)].second;
        };
        while (end < order.size() && areaOf(order[end]) == areaOf(order[begin]))
            ++end;
        for (int i = static_cast<int>(end) - 1; i > static_cast<int>(begin); --i) {
            const int j = rng.rangeInt(static_cast<int>(begin), i);
            std::swap(order[static_cast<std::size_t>(i)],
                      order[static_cast<std::size_t>(j)]);
        }
        begin = end;
    }
    return order;
}

bool carveAndStampRoad(LayoutGrid& grid, GridPoint from, GridPoint to) {
    std::vector<GridPoint> path;
    if (!carvePath(grid, from, to, kBlocked, PathCosts{}, path)) return false;
    for (const auto& cell : path) grid.addFlags(cell.x, cell.y, layoutFlag(LayoutFlag::Road));
    return true;
}

GridPoint nearestPlazaCell(const LayoutRect& plaza, GridPoint target) {
    GridPoint best{plaza.x, plaza.y};
    int bestDist = 1 << 30;
    for (int y = plaza.y; y < plaza.y + plaza.h; ++y) {
        for (int x = plaza.x; x < plaza.x + plaza.w; ++x) {
            const int d = std::abs(x - target.x) + std::abs(y - target.y);
            if (d < bestDist) {
                bestDist = d;
                best = {x, y};
            }
        }
    }
    return best;
}

bool validateAndRepair(LayoutGrid& grid, const std::vector<Placed>& placed,
                       const LayoutRect& plaza, const std::vector<GridPoint>& gates) {
    const PathCosts costs{};
    const int maxIterations = static_cast<int>(placed.size()) + 6;
    for (int iter = 0; iter <= maxIterations; ++iter) {
        bool repaired = false;
        // Street-adjacent door per building.
        for (const auto& entry : placed) {
            const std::vector<GridPoint> candidates = doorCandidates(entry.rect);
            bool hasStreetDoor = false;
            for (const auto& cell : candidates)
                if (grid.has(cell.x, cell.y, kLayoutStreetMask)) hasStreetDoor = true;
            if (hasStreetDoor) continue;
            GridPoint target{-1, -1};
            for (const auto& cell : candidates) {
                if (grid.inBounds(cell.x, cell.y) && grid.walkable(cell.x, cell.y)) {
                    target = cell;
                    break;
                }
            }
            if (target.x < 0) return false;
            GridPoint from{-1, -1};
            int bestDist = 1 << 30;
            for (int y = 0; y < grid.height; ++y)
                for (int x = 0; x < grid.width; ++x) {
                    if (!grid.has(x, y, kLayoutStreetMask)) continue;
                    const int d = std::abs(x - target.x) + std::abs(y - target.y);
                    if (d < bestDist) {
                        bestDist = d;
                        from = {x, y};
                    }
                }
            if (from.x < 0) return false;
            if (!carveAndStampRoad(grid, from, target)) return false;
            repaired = true;
        }
        // Reachability from the plaza.
        std::vector<GridPoint> plazaCells;
        for (int y = plaza.y; y < plaza.y + plaza.h; ++y)
            for (int x = plaza.x; x < plaza.x + plaza.w; ++x)
                plazaCells.push_back({x, y});
        const std::vector<char> reachable = reachableMask(grid, plazaCells, kBlocked);
        const auto isReachable = [&grid, &reachable](GridPoint cell) {
            return grid.inBounds(cell.x, cell.y) &&
                reachable[static_cast<std::size_t>(grid.index(cell.x, cell.y))];
        };
        std::vector<GridPoint> unreachable;
        for (const auto& gate : gates)
            if (!isReachable(gate)) unreachable.push_back(gate);
        for (const auto& entry : placed) {
            bool anyReachable = false;
            for (const auto& cell : doorCandidates(entry.rect))
                if (isReachable(cell)) anyReachable = true;
            if (!anyReachable) {
                for (const auto& cell : doorCandidates(entry.rect)) {
                    if (grid.inBounds(cell.x, cell.y) && grid.walkable(cell.x, cell.y)) {
                        unreachable.push_back(cell);
                        break;
                    }
                }
            }
        }
        if (unreachable.empty() && !repaired) return true;
        if (unreachable.empty()) continue;
        const GridPoint target = unreachable.front();
        GridPoint from{-1, -1};
        int bestDist = 1 << 30;
        for (int y = 0; y < grid.height; ++y)
            for (int x = 0; x < grid.width; ++x) {
                if (!reachable[static_cast<std::size_t>(grid.index(x, y))]) continue;
                const int d = std::abs(x - target.x) + std::abs(y - target.y);
                if (d < bestDist) {
                    bestDist = d;
                    from = {x, y};
                }
            }
        if (from.x < 0) return false;
        if (!carveAndStampRoad(grid, from, target)) return false;
    }
    return false;
}

bool attemptLayout(const registry::TownDefinition& town, const TownLayoutContext& context,
                   int width, int height, int gapTier, int attemptSalt,
                   LayoutGrid& outGrid, std::vector<Placed>& outPlaced) {
    LayoutGrid grid(width, height);
    core::SeededRng rng(stableSeed(town.id + "|layout",
                                   static_cast<std::uint64_t>(attemptSalt * 7919 + 13)));
    const std::string& tierId = town.tierId;

    // Footprints and classification.
    struct EntryInfo {
        PlaceClass cls{PlaceClass::Major};
        int w{3};
        int h{2};
    };
    std::vector<EntryInfo> infos(town.buildings.size());
    for (std::size_t i = 0; i < town.buildings.size(); ++i) {
        infos[i].cls = classify(town.buildings[i]);
        const auto fp = footprintFor(town, town.buildings[i], infos[i].cls);
        infos[i].w = fp.first;
        infos[i].h = fp.second;
    }
    std::vector<std::pair<int, int>> footprints;
    footprints.reserve(infos.size());
    for (const auto& info : infos) footprints.emplace_back(info.w, info.h);

    // Plaza.
    const auto [plazaW, plazaH] = plazaSizeFor(tierId);
    const int plazaX = std::clamp(width / 2 + rng.rangeInt(-2, 2) - plazaW / 2, 2,
                                  std::max(2, width - 2 - plazaW));
    const int plazaY = std::clamp(height / 2 + rng.rangeInt(-2, 2) - plazaH / 2, 2,
                                  std::max(2, height - 2 - plazaH));
    const LayoutRect plaza{plazaX, plazaY, plazaW, plazaH};
    grid.addFlags(plaza, layoutFlag(LayoutFlag::Plaza) |
                             layoutFlag(LayoutFlag::Reserved));

    // Gates: E/W baseline pair plus up to two direction extras (max 4).
    std::vector<GridPoint> gates;
    const int plazaCenterY = plaza.y + plaza.h / 2;
    const int gateY = std::clamp(plazaCenterY, 2, std::max(2, height - 3));
    gates.push_back({0, gateY});
    gates.push_back({width - 1, gateY});
    {
        std::set<std::pair<int, int>> claimed{{1, 0}, {-1, 0}};
        std::vector<std::string> neighborIds;
        for (const auto& [id, hours] : town.travelHours) {
            (void)hours;
            neighborIds.push_back(id);
        }
        std::sort(neighborIds.begin(), neighborIds.end());
        const GridPoint center{plaza.x + plaza.w / 2, plaza.y + plaza.h / 2};
        for (const auto& neighborId : neighborIds) {
            if (static_cast<int>(gates.size()) >= 4) break;
            const registry::TownDefinition* neighbor = nullptr;
            for (const auto& candidate : context.allTowns)
                if (candidate.id == neighborId) neighbor = &candidate;
            if (neighbor == nullptr || neighbor->mapGX < 0 || town.mapGX < 0) continue;
            const int dx = neighbor->mapGX - town.mapGX;
            const int dy = neighbor->mapGY - town.mapGY;
            if (dx == 0 && dy == 0) continue;
            const auto sgn = [](int v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); };
            if (!claimed.insert({sgn(dx), sgn(dy)}).second) continue;
            const float len = std::sqrt(static_cast<float>(dx * dx + dy * dy));
            GridPoint candidate = center;
            for (float t = 0.0f; t < len * 4.0f; t += 0.25f) {
                const int x = center.x + static_cast<int>(std::round(dx / len * t));
                const int y = center.y + static_cast<int>(std::round(dy / len * t));
                if (!grid.inBounds(x, y)) break;
                candidate = {x, y};
            }
            if (std::find(gates.begin(), gates.end(), candidate) != gates.end())
                continue;
            gates.push_back(candidate);
        }
    }
    for (const auto& gate : gates)
        grid.addFlags(gate.x, gate.y, layoutFlag(LayoutFlag::Gate) |
                                          layoutFlag(LayoutFlag::Road) |
                                          layoutFlag(LayoutFlag::Reserved));

    // Primary roads: plaza -> each gate.
    for (const auto& gate : gates) {
        const GridPoint from = nearestPlazaCell(plaza, gate);
        carveAndStampRoad(grid, from, gate);
    }

    std::vector<Placed> placed;

    // Exhaustive placement helper with a one-step relax ladder.
    const auto tryPlace = [&](int index,
                              const std::function<float(int, const LayoutRect&,
                                                        const LayoutGrid&,
                                                        const std::vector<int>&,
                                                        const std::vector<int>&,
                                                        bool)>& costFn,
                              bool relaxedPlazaHard) -> bool {
        const int w = infos[static_cast<std::size_t>(index)].w;
        const int h = infos[static_cast<std::size_t>(index)].h;
        // One spacing tier per attempt: gapTier is the Chebyshev rect gap
        // (3 = two empty cells). No per-building relaxation to touching.
        for (int tierGap : {gapTier}) {
            const std::vector<int> plazaField =
                distanceField(grid, layoutFlag(LayoutFlag::Plaza), kBlocked);
            const std::vector<int> roadField = distanceField(
                grid, kLayoutStreetMask, kBlocked);
            LayoutRect out;
            const bool found = bestRectPosition(
                grid, w, h,
                [&](const LayoutRect& rect) {
                    if (!rectInside(grid, rect, tierGap >= 3 ? 3 : 2)) return false;
                    if (!cellsFree(grid, rect)) return false;
                    if (!gapsOk(rect, placed, tierGap)) return false;
                    if (!relaxedPlazaHard && infos[static_cast<std::size_t>(index)].cls ==
                                                PlaceClass::Major &&
                        tierGap >= 2 && rectMinField(rect, plazaField, grid) < 2)
                        return false;
                    return true;
                },
                [&](const LayoutRect& rect) {
                    return costFn(index, rect, grid, plazaField, roadField,
                                  tierGap < gapTier);
                },
                out);
            if (!found) continue;
            placed.push_back({index, infos[static_cast<std::size_t>(index)].cls, out});
            grid.stampBuilding(out, index);
            return true;
        }
        return false;
    };

    const auto jitter = [&town](int index, const LayoutRect& rect) {
        return candidateJitter(town.id, town.buildings[static_cast<std::size_t>(index)].id,
                               rect);
    };

    // Specials (shrines) first: plaza band [2..3].
    for (std::size_t i = 0; i < infos.size(); ++i) {
        if (infos[i].cls != PlaceClass::Special) continue;
        const int idx = static_cast<int>(i);
        const bool ok = tryPlace(idx,
            [&jitter](int index, const LayoutRect& rect, const LayoutGrid& g,
                      const std::vector<int>& plazaField, const std::vector<int>&,
                      bool relaxed) {
                const int d = rectMinField(rect, plazaField, g);
                return bandPenalty(d, relaxed ? 1 : 2, 4) + jitter(index, rect);
            }, false);
        if (!ok) return false;
    }

    // Majors ring.
    {
        std::vector<int> majors;
        for (std::size_t i = 0; i < infos.size(); ++i)
            if (infos[i].cls == PlaceClass::Major) majors.push_back(static_cast<int>(i));
        const auto order = placementOrder(majors, footprints, rng);
        for (const int idx : order) {
            const bool ok = tryPlace(idx,
                [&jitter](int index, const LayoutRect& rect, const LayoutGrid& g,
                          const std::vector<int>& plazaField,
                          const std::vector<int>& roadField, bool relaxed) {
                    const int plazaDist = rectMinField(rect, plazaField, g);
                    float score = bandPenalty(plazaDist, relaxed ? 1 : 3,
                                              relaxed ? 99 : 10) * 25.0f;
                    if (!relaxed) score += static_cast<float>(ringMinField(rect, roadField, g)) * 1.0f;
                    return score + jitter(index, rect);
                }, false);
            if (!ok) return false;
        }
    }

    // Connector roads: MST over plaza mouths + gates + one door node per major.
    {
        std::vector<GridPoint> nodes;
        const auto addNode = [&grid, &nodes](GridPoint point) {
            if (!grid.inBounds(point.x, point.y)) return;
            if ((grid.at(point.x, point.y) & kBlocked) != 0) return;
            if (std::find(nodes.begin(), nodes.end(), point) == nodes.end())
                nodes.push_back(point);
        };
        const GridPoint mouths[4] = {
            {plaza.x + plaza.w / 2, plaza.y - 1},
            {plaza.x + plaza.w / 2, plaza.y + plaza.h},
            {plaza.x - 1, plaza.y + plaza.h / 2},
            {plaza.x + plaza.w, plaza.y + plaza.h / 2}};
        for (const auto& mouth : mouths) {
            if (grid.inBounds(mouth.x, mouth.y) && grid.walkable(mouth.x, mouth.y))
                addNode(mouth);
            else
                addNode(nearestPlazaCell(plaza, mouth));
        }
        for (const auto& gate : gates) addNode(gate);
        const std::vector<int> roadField =
            distanceField(grid, kLayoutStreetMask, kBlocked);
        for (const auto& entry : placed) {
            if (entry.cls != PlaceClass::Major && entry.cls != PlaceClass::Special)
                continue;
            int bestRank = 1 << 30;
            int bestField = 99;
            GridPoint best{-1, -1};
            const auto candidates = doorCandidates(entry.rect);
            for (int rank = 0; rank < static_cast<int>(candidates.size()); ++rank) {
                const auto& cell = candidates[static_cast<std::size_t>(rank)];
                if (!grid.inBounds(cell.x, cell.y) || !grid.walkable(cell.x, cell.y))
                    continue;
                const int fv = roadField[static_cast<std::size_t>(grid.index(cell.x, cell.y))];
                const int fieldValue = fv < 0 ? 99 : fv;
                if (fieldValue < bestField || (fieldValue == bestField && rank < bestRank)) {
                    bestField = fieldValue;
                    bestRank = rank;
                    best = cell;
                }
            }
            if (best.x >= 0) addNode(best);
        }
        const auto edges = minimumSpanningTree(nodes);
        std::set<std::pair<int, int>> mstPairs;
        for (const auto& [a, b] : edges) {
            mstPairs.insert({std::min(a, b), std::max(a, b)});
            carveAndStampRoad(grid, nodes[static_cast<std::size_t>(a)],
                              nodes[static_cast<std::size_t>(b)]);
        }
        // Loop edges: accept short non-MST pairs that add >= 2 new road cells.
        std::vector<std::pair<int, int>> candidates;
        for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
            for (int j = i + 1; j < static_cast<int>(nodes.size()); ++j)
                if (!mstPairs.count({i, j})) candidates.emplace_back(i, j);
        std::sort(candidates.begin(), candidates.end(),
                  [&nodes](const std::pair<int, int>& a, const std::pair<int, int>& b) {
                      const auto dist = [&nodes](std::pair<int, int> p) {
                          return std::abs(nodes[static_cast<std::size_t>(p.first)].x -
                                          nodes[static_cast<std::size_t>(p.second)].x) +
                              std::abs(nodes[static_cast<std::size_t>(p.first)].y -
                                       nodes[static_cast<std::size_t>(p.second)].y);
                      };
                      if (dist(a) != dist(b)) return dist(a) < dist(b);
                      return a < b;
                  });
        int accepted = 0;
        const int loopBudget = tierLoopsFor(tierId);
        int tried = 0;
        for (const auto& [a, b] : candidates) {
            if (accepted >= loopBudget || tried >= 8) break;
            ++tried;
            LayoutGrid scratch = grid;
            std::vector<GridPoint> path;
            if (!carvePath(scratch, nodes[static_cast<std::size_t>(a)],
                           nodes[static_cast<std::size_t>(b)], kBlocked, PathCosts{},
                           path))
                continue;
            int fresh = 0;
            for (const auto& cell : path)
                if (!scratch.has(cell.x, cell.y, kLayoutStreetMask)) ++fresh;
            if (fresh < 2) continue;
            for (const auto& cell : path)
                grid.addFlags(cell.x, cell.y, layoutFlag(LayoutFlag::Road));
            ++accepted;
        }
    }

    // Residential infill fronting roads, outside the majors' ring.
    {
        std::vector<int> homes;
        for (std::size_t i = 0; i < infos.size(); ++i)
            if (infos[i].cls == PlaceClass::Residence) homes.push_back(static_cast<int>(i));
        const auto order = placementOrder(homes, footprints, rng);
        for (const int idx : order) {
            const bool ok = tryPlace(idx,
                [&jitter, width, height](int index, const LayoutRect& rect,
                                         const LayoutGrid& g,
                                         const std::vector<int>& plazaField,
                                         const std::vector<int>& roadField,
                                         bool relaxed) {
                    (void)relaxed;
                    const int front = ringMinField(rect, roadField, g);
                    const int plazaDist = rectMinField(rect, plazaField, g);
                    const int border = std::min(
                        {rect.x, rect.y, width - (rect.x + rect.w),
                         height - (rect.y + rect.h)});
                    return static_cast<float>(front) * 6.0f +
                        static_cast<float>(std::max(0, 7 - plazaDist)) * 5.0f +
                        static_cast<float>(border) + jitter(index, rect);
                }, true);
            if (!ok) return false;
        }
    }

    // Farms at the edge, with a garden row behind them.
    for (std::size_t i = 0; i < infos.size(); ++i) {
        if (infos[i].cls != PlaceClass::Farm) continue;
        const int idx = static_cast<int>(i);
        const bool ok = tryPlace(idx,
            [&jitter, width, height](int index, const LayoutRect& rect,
                                     const LayoutGrid& g,
                                     const std::vector<int>& plazaField,
                                     const std::vector<int>&, bool relaxed) {
                (void)plazaField;
                (void)relaxed;
                (void)g;
                const int border = std::min({rect.x, rect.y, width - (rect.x + rect.w),
                                             height - (rect.y + rect.h)});
                return static_cast<float>(border) * 3.0f + jitter(index, rect);
            }, true);
        if (!ok) return false;
        const LayoutRect farmRect = placed.back().rect;
        const int farmCx = farmRect.x + farmRect.w / 2;
        const int farmCy = farmRect.y + farmRect.h / 2;
        const int plazaCx = plaza.x + plaza.w / 2;
        const int plazaCy = plaza.y + plaza.h / 2;
        const bool horizontal = std::abs(farmCx - plazaCx) >= std::abs(farmCy - plazaCy);
        std::vector<GridPoint> row;
        if (horizontal) {
            const int x = farmCx >= plazaCx ? farmRect.x + farmRect.w : farmRect.x - 1;
            for (int y = farmRect.y; y < farmRect.y + farmRect.h; ++y) row.push_back({x, y});
        } else {
            const int y = farmCy >= plazaCy ? farmRect.y + farmRect.h : farmRect.y - 1;
            for (int x = farmRect.x; x < farmRect.x + farmRect.w; ++x) row.push_back({x, y});
        }
        for (const auto& cell : row) {
            if (!grid.inBounds(cell.x, cell.y)) continue;
            if ((grid.at(cell.x, cell.y) & kNeverBuild) != 0) continue;
            grid.addFlags(cell.x, cell.y, layoutFlag(LayoutFlag::Garden) |
                                             layoutFlag(LayoutFlag::Reserved));
        }
    }

    // Filler by smoothed noise.
    {
        const std::vector<float> noise =
            valueNoiseField(grid, stableSeed(town.id + "|filler"), 4);
        const bool arid = context.fillerProfile == "arid";
        const float gardenThreshold = arid ? 0.78f : 0.45f;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (grid.at(x, y) != 0) continue;
                const float v = noise[static_cast<std::size_t>(grid.index(x, y))];
                grid.addFlags(x, y, layoutFlag(v > gardenThreshold
                                             ? LayoutFlag::Garden
                                             : LayoutFlag::Dirt));
            }
        }
    }

    if (!validateAndRepair(grid, placed, plaza, gates)) return false;
    outGrid = std::move(grid);
    outPlaced = std::move(placed);
    return true;
}

} // namespace

TownLayoutResult TownLayoutEngine::generate(registry::TownDefinition& town,
                                            const TownLayoutContext& context) {
    TownLayoutResult result;
    std::string profile;
    if (!fillerProfileFor(town, context.biomes, profile)) {
        result.diagnostics.push_back("unknown layoutBiome: " + town.layoutBiome);
        applyLegacyFallback(town);
        result.usedFallback = true;
        std::fprintf(stderr, "[town-layout] fallback: %s (unknown layoutBiome)\n",
                     town.id.c_str());
        return result;
    }

    // Footprints first (map sizing depends on them).
    std::vector<std::pair<int, int>> footprints;
    for (const auto& building : town.buildings)
        footprints.push_back(footprintFor(town, building, classify(building)));

    const auto [plazaW, plazaH] = plazaSizeFor(town.tierId);
    int targetArea = plazaW * plazaH * 2 + 64;
    for (const auto& [w, h] : footprints) targetArea += (w + 3) * (h + 3);

    const auto ladder = sizeLadder(town.tierId);
    int chosen = static_cast<int>(ladder.size()) - 1;
    for (int i = 0; i < static_cast<int>(ladder.size()); ++i) {
        if (ladder[static_cast<std::size_t>(i)].first *
                ladder[static_cast<std::size_t>(i)].second >=
            targetArea) {
            chosen = i;
            break;
        }
    }
    struct Attempt {
        int sizeIdx;
        int gap;
    };
    std::vector<Attempt> attempts;
    const auto addAttempt = [&attempts](int sizeIdx, int gap, int ladderSize) {
        sizeIdx = std::clamp(sizeIdx, 0, ladderSize - 1);
        for (const auto& existing : attempts)
            if (existing.sizeIdx == sizeIdx && existing.gap == gap) return;
        attempts.push_back({sizeIdx, gap});
    };
    const int ladderSize = static_cast<int>(ladder.size());
    addAttempt(chosen, 3, ladderSize);
    addAttempt(chosen + 1, 3, ladderSize);
    addAttempt(chosen + 2, 3, ladderSize);
    addAttempt(chosen + 3, 3, ladderSize);
    addAttempt(chosen, 2, ladderSize);
    addAttempt(chosen + 1, 2, ladderSize);

    TownLayoutContext effective = context;
    effective.fillerProfile = profile;
    for (int attemptIndex = 0; attemptIndex < static_cast<int>(attempts.size());
         ++attemptIndex) {
        const auto& attempt = attempts[static_cast<std::size_t>(attemptIndex)];
        const auto [w, h] = ladder[static_cast<std::size_t>(attempt.sizeIdx)];
        LayoutGrid grid;
        std::vector<Placed> placed;
        if (!attemptLayout(town, effective, w, h, attempt.gap, attemptIndex, grid,
                           placed))
            continue;
        // Commit.
        town.mapWidth = w;
        town.mapHeight = h;
        for (const auto& entry : placed) {
            auto& building = town.buildings[static_cast<std::size_t>(entry.index)];
            building.gridX = entry.rect.x;
            building.gridY = entry.rect.y;
            building.width = entry.rect.w;
            building.height = entry.rect.h;
        }
        town.mapCells.clear();
        town.mapCells.reserve(static_cast<std::size_t>(w * h));
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const int i = grid.index(x, y);
                const std::uint16_t flags = grid.flags[static_cast<std::size_t>(i)];
                registry::TownMapCellDefinition cell;
                cell.gridX = x;
                cell.gridY = y;
                const int slot = grid.buildingSlot[static_cast<std::size_t>(i)];
                if (slot >= 0) {
                    cell.kind = "building";
                    cell.buildingId =
                        town.buildings[static_cast<std::size_t>(slot)].id;
                } else if ((flags & layoutFlag(LayoutFlag::Gate)) != 0)
                    cell.kind = "gate";
                else if ((flags & layoutFlag(LayoutFlag::Plaza)) != 0)
                    cell.kind = "plaza";
                else if ((flags & layoutFlag(LayoutFlag::Road)) != 0)
                    cell.kind = "street";
                else if ((flags & layoutFlag(LayoutFlag::Water)) != 0)
                    cell.kind = "water";
                else if ((flags & layoutFlag(LayoutFlag::Garden)) != 0)
                    cell.kind = "garden";
                else
                    cell.kind = "dirt";
                town.mapCells.push_back(std::move(cell));
            }
        }
        return result;
    }

    result.diagnostics.push_back("all layout attempts failed");
    applyLegacyFallback(town);
    result.usedFallback = true;
    std::fprintf(stderr, "[town-layout] fallback: %s (all attempts failed)\n",
                 town.id.c_str());
    return result;
}

void TownLayoutEngine::applyLegacyFallback(registry::TownDefinition& town) {
    const int count = static_cast<int>(town.buildings.size());
    const int columns =
        std::clamp(static_cast<int>(std::ceil(std::sqrt(std::max(1, count)))), 2, 4);
    const int rows = (count + columns - 1) / columns;
    town.mapWidth = std::max(18, 4 + columns * 4);
    town.mapHeight = std::max(12, 4 + rows * 3);
    town.mapCells.clear();
    for (int y = 0; y < town.mapHeight; ++y)
        for (int x = 0; x < town.mapWidth; ++x)
            town.mapCells.push_back({x, y, "street", ""});
    int index = 0;
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns && index < count; ++column, ++index) {
            auto& building = town.buildings[static_cast<std::size_t>(index)];
            building.gridX = 2 + column * 4;
            building.gridY = 2 + row * 3;
            building.width = 2;
            building.height = 2;
        }
    }
    for (auto& cell : town.mapCells) {
        if ((cell.gridX == 0 || cell.gridX == town.mapWidth - 1) &&
            cell.gridY == town.mapHeight / 2)
            cell.kind = "gate";
        if (cell.gridX == town.mapWidth / 2 && cell.gridY == town.mapHeight / 2 &&
            cell.kind == "street")
            cell.kind = "plaza";
    }
    for (const auto& building : town.buildings) {
        for (int y = building.gridY; y < building.gridY + building.height; ++y) {
            for (int x = building.gridX; x < building.gridX + building.width; ++x) {
                if (x < 0 || y < 0 || x >= town.mapWidth || y >= town.mapHeight)
                    continue;
                for (auto& cell : town.mapCells)
                    if (cell.gridX == x && cell.gridY == y) {
                        cell.kind = "building";
                        cell.buildingId = building.id;
                    }
            }
        }
    }
}

std::vector<NpcAnchor> TownLayoutEngine::buildNpcAnchors(
    const registry::TownDefinition& town) {
    std::vector<NpcAnchor> anchors;
    for (const auto& building : town.buildings) {
        int x = -1, y = -1;
        if (TownMapEngine::doorApproach(town, building, x, y))
            anchors.push_back({"door:" + building.id, "door", {x, y}, 2});
    }
    int plazaIndex = 0;
    std::vector<GridPoint> plazaCells;
    for (const auto& cell : town.mapCells)
        if (cell.kind == "plaza") plazaCells.push_back({cell.gridX, cell.gridY});
    for (const auto& cell : plazaCells)
        anchors.push_back({"plaza:" + std::to_string(plazaIndex++), "plaza", cell, 1});
    // Street overflow: street cells orthogonally adjacent to the plaza.
    int streetIndex = 0;
    static constexpr int dx[4] = {1, -1, 0, 0};
    static constexpr int dy[4] = {0, 0, 1, -1};
    for (const auto& cell : town.mapCells) {
        if (cell.kind != "street") continue;
        bool adjacent = false;
        for (int dir = 0; dir < 4 && !adjacent; ++dir) {
            const auto* hit = TownMapEngine::cellAt(town, cell.gridX + dx[dir],
                                                    cell.gridY + dy[dir]);
            adjacent = hit != nullptr && hit->kind == "plaza";
        }
        if (adjacent)
            anchors.push_back({"street:" + std::to_string(streetIndex++), "street",
                               {cell.gridX, cell.gridY}, 1});
    }
    int gateIndex = 0;
    for (const auto& cell : town.mapCells)
        if (cell.kind == "gate")
            anchors.push_back({"gate:" + std::to_string(gateIndex++), "gate",
                               {cell.gridX, cell.gridY}, 1});
    return anchors;
}

bool TownLayoutEngine::fillerProfileFor(
    const registry::TownDefinition& town,
    const std::vector<registry::BiomeDefinition>& biomes, std::string& outProfile) {
    outProfile = "verdant";
    if (town.layoutBiome.empty()) return true;
    for (const auto& biome : biomes) {
        if (biome.id != town.layoutBiome) continue;
        if (biome.family == "earth" || biome.family == "volcanic" ||
            biome.family == "blight")
            outProfile = "arid";
        return true;
    }
    return false;
}

} // namespace terra::systems
