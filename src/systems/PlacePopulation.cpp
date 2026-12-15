#include "systems/PlacePopulation.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace terra::systems {
namespace {

bool sameCell(GridPoint a, GridPoint b) { return a.x == b.x && a.y == b.y; }

} // namespace

std::vector<NpcSlot> bindNpcSlots(const LayoutGrid& grid,
                                  const std::vector<NpcAnchor>& anchors,
                                  const std::vector<std::string>& npcIds,
                                  const std::string& placeId,
                                  GridPoint avoidCell,
                                  const PreferredAnchorFn& preferred) {
    std::vector<NpcSlot> slots;
    if (anchors.empty() || npcIds.empty()) return slots;

    std::vector<std::string> ids = npcIds;
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());

    std::unordered_map<std::string, int> anchorIndex;
    for (int i = 0; i < static_cast<int>(anchors.size()); ++i)
        anchorIndex.emplace(anchors[static_cast<std::size_t>(i)].id, i);

    // Reachable = union of components containing an anchor cell, so fan-out
    // cells are guaranteed connected to an anchor by walkable steps.
    std::vector<GridPoint> anchorCells;
    anchorCells.reserve(anchors.size());
    for (const auto& anchor : anchors) anchorCells.push_back(anchor.cell);
    const std::vector<char> reachable =
        reachableMask(grid, anchorCells, kLayoutBlockedMask);
    const auto isReachable = [&](GridPoint cell) {
        return grid.inBounds(cell.x, cell.y) &&
            reachable[static_cast<std::size_t>(grid.index(cell.x, cell.y))];
    };

    std::vector<int> usedCapacity(anchors.size(), 0);
    std::unordered_set<int> claimedCells; // fan-out cells only (anchor seats may repeat to capacity)

    // Spiral offsets around an anchor, radius 1..4.
    std::vector<GridPoint> spiral;
    for (int radius = 1; radius <= 4; ++radius) {
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = -radius; dx <= radius; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != radius) continue;
                spiral.push_back({dx, dy});
            }
        }
    }

    for (const auto& npcId : ids) {
        int chosen = -1;
        if (preferred) {
            const std::string wanted = preferred(npcId);
            const auto found = anchorIndex.find(wanted);
            if (found != anchorIndex.end()) chosen = found->second;
        }
        const std::uint64_t hash = stableSeed(placeId + "|" + npcId);
        if (chosen < 0) {
            const int start = static_cast<int>(hash % anchors.size());
            for (int step = 0; step < static_cast<int>(anchors.size()); ++step) {
                const int idx = (start + step) % static_cast<int>(anchors.size());
                const int capacity =
                    std::max(1, anchors[static_cast<std::size_t>(idx)].capacity);
                if (usedCapacity[static_cast<std::size_t>(idx)] < capacity) {
                    chosen = idx;
                    break;
                }
            }
        }
        if (chosen < 0)
            chosen = static_cast<int>(hash % anchors.size());

        const NpcAnchor& anchor = anchors[static_cast<std::size_t>(chosen)];
        const int capacity = std::max(1, anchor.capacity);
        GridPoint cell = anchor.cell;
        const bool seatFree = usedCapacity[static_cast<std::size_t>(chosen)] < capacity &&
            !(sameCell(cell, avoidCell) &&
              usedCapacity[static_cast<std::size_t>(chosen)] == 0);
        if (seatFree) {
            ++usedCapacity[static_cast<std::size_t>(chosen)];
        } else {
            // Fan out to the first free walkable reachable neighbor cell.
            bool placed = false;
            for (const auto& offset : spiral) {
                const GridPoint candidate{anchor.cell.x + offset.x,
                                          anchor.cell.y + offset.y};
                if (sameCell(candidate, avoidCell)) continue;
                if (!grid.walkable(candidate.x, candidate.y)) continue;
                if (!isReachable(candidate)) continue;
                const int ci = grid.index(candidate.x, candidate.y);
                if (claimedCells.count(ci)) continue;
                claimedCells.insert(ci);
                cell = candidate;
                placed = true;
                break;
            }
            if (!placed) ++usedCapacity[static_cast<std::size_t>(chosen)];
        }
        slots.push_back({npcId, anchor.id, cell});
    }
    return slots;
}

} // namespace terra::systems
