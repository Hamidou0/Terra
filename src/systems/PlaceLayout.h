#pragma once

#include "core/Rng.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace terra::systems {

struct GridPoint {
    int x{0};
    int y{0};
    bool operator==(const GridPoint&) const = default;
};

struct LayoutRect {
    int x{0};
    int y{0};
    int w{0};
    int h{0};
    bool operator==(const LayoutRect&) const = default;
};

// Occupancy layers for a layout grid. A cell may carry several flags
// (e.g. Road|Plaza); emission rules decide the final cell kind.
enum class LayoutFlag : std::uint16_t {
    None = 0,
    Road = 1u << 0,      // street
    Plaza = 1u << 1,
    Gate = 1u << 2,
    Water = 1u << 3,
    Building = 1u << 4,
    Garden = 1u << 5,    // filler greenery or farm garden
    Dirt = 1u << 6,      // bare filler
    Structure = 1u << 7, // walls/trees/rocks in later place types (unwalkable)
    Prop = 1u << 8,      // resource/decor cell
    Anchor = 1u << 9,    // NPC anchor cell (still walkable)
    Reserved = 1u << 10, // never overwritten by filler or scatter
};

constexpr std::uint16_t layoutFlag(LayoutFlag flag) {
    return static_cast<std::uint16_t>(flag);
}

// Combined mask of every flag that blocks walking.
constexpr std::uint16_t kLayoutBlockedMask =
    layoutFlag(LayoutFlag::Water) | layoutFlag(LayoutFlag::Building) |
    layoutFlag(LayoutFlag::Structure);

// Combined mask of every flag that counts as a street for doors/frontage.
constexpr std::uint16_t kLayoutStreetMask =
    layoutFlag(LayoutFlag::Road) | layoutFlag(LayoutFlag::Plaza) |
    layoutFlag(LayoutFlag::Gate);

struct LayoutGrid {
    int width{0};
    int height{0};
    std::vector<std::uint16_t> flags;       // width*height, row-major
    std::vector<int> buildingSlot;          // index into the caller's buildings, -1

    LayoutGrid() = default;
    LayoutGrid(int w, int h);

    bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height; }
    int index(int x, int y) const { return y * width + x; }
    std::uint16_t at(int x, int y) const;
    bool has(int x, int y, std::uint16_t mask) const {
        return inBounds(x, y) && (at(x, y) & mask) != 0;
    }
    void addFlags(int x, int y, std::uint16_t mask);
    void clearFlags(int x, int y, std::uint16_t mask);
    void addFlags(const LayoutRect& rect, std::uint16_t mask);
    void stampBuilding(const LayoutRect& rect, int slot);
    bool walkable(int x, int y) const {
        return inBounds(x, y) && (at(x, y) & kLayoutBlockedMask) == 0;
    }
};

// Deterministic helpers. No global RNG anywhere in layout code.
std::uint64_t stableSeed(std::string_view text, std::uint64_t salt = 0);
void shuffleIndices(std::vector<int>& indices, core::SeededRng& rng);

// Chebyshev cell gap between two rects: 0 when overlapping, 1 when touching
// edge/corner, 2 when at least one empty cell separates them.
int rectCellGap(const LayoutRect& a, const LayoutRect& b);
bool rectInside(const LayoutGrid& grid, const LayoutRect& rect, int margin = 0);

// Multi-source BFS distance transform; -1 = unreachable. Source cells are
// distance 0; expansion may not cross cells carrying any `blockedMask` flag
// (source cells themselves are always included).
std::vector<int> distanceField(const LayoutGrid& grid, std::uint16_t sourceMask,
                               std::uint16_t blockedMask);

// Exhaustive placement search: every in-bounds top-left position accepted by
// `legal` is scored by `cost`; the lowest wins (ties broken by a small
// seeded jitter added by the caller in its cost function, then scan order).
bool bestRectPosition(const LayoutGrid& grid, int w, int h,
                      const std::function<bool(const LayoutRect&)>& legal,
                      const std::function<float(const LayoutRect&)>& cost,
                      LayoutRect& out);

// Prim MST over the complete graph of `nodes` with Manhattan weights.
// Deterministic tie-break by (weight, lower index, higher index).
std::vector<std::pair<int, int>> minimumSpanningTree(
    const std::vector<GridPoint>& nodes);

struct PathCosts {
    int road{20};   // existing Road/Plaza/Gate cells
    int filler{30}; // open ground
    int bend{5};    // extra per direction change (heading-state A*)
};

// A* over (x, y, heading). Cells carrying any `blockedMask` flag are
// impassable except the endpoints. Integer costs keep ties deterministic:
// priority is (cost, insertion counter), neighbors expand in E, S, W, N
// order. The returned path includes both endpoints.
bool carvePath(const LayoutGrid& grid, GridPoint from, GridPoint to,
               std::uint16_t blockedMask, const PathCosts& costs,
               std::vector<GridPoint>& outPath);

// Smoothed value noise: coarse seeded lattice (cell size ~4) bilinearly
// interpolated with smoothstep -> per-cell 0..1 field.
std::vector<float> valueNoiseField(const LayoutGrid& grid, std::uint64_t seed,
                                   int latticeCell);

// BFS reachability from `seeds` over cells not carrying `blockedMask`.
std::vector<char> reachableMask(const LayoutGrid& grid,
                                const std::vector<GridPoint>& seeds,
                                std::uint16_t blockedMask);

} // namespace terra::systems
