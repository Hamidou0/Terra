#include "systems/WildlifeEngine.h"

#include <algorithm>
#include <unordered_set>

namespace terra::systems {
namespace {

int speciesWeight(const registry::AnimalDefinition& animal) {
    // Common beasts dominate; spirit beasts are rarer.
    if (animal.tier >= 2) return 1;
    if (animal.tier == 1) return 2;
    return 3;
}

} // namespace

std::vector<WildBeast> WildlifeEngine::generate(
    const LayoutGrid& grid, GridPoint entrance, const std::string& placeId,
    const std::vector<const registry::AnimalDefinition*>& eligible,
    core::SeededRng& rng) {
    std::vector<WildBeast> beasts;
    if (eligible.empty() || grid.width <= 0) return beasts;

    const std::vector<char> reachable =
        reachableMask(grid, {entrance}, kLayoutBlockedMask);
    const auto eligibleCell = [&](GridPoint cell) {
        if (!grid.walkable(cell.x, cell.y)) return false;
        if (!reachable[static_cast<std::size_t>(grid.index(cell.x, cell.y))])
            return false;
        if (std::abs(cell.x - entrance.x) + std::abs(cell.y - entrance.y) < 3)
            return false;
        if (grid.has(cell.x, cell.y,
                     layoutFlag(LayoutFlag::Prop) | layoutFlag(LayoutFlag::Anchor)))
            return false;
        return true;
    };

    std::vector<GridPoint> candidates;
    for (int y = 0; y < grid.height; ++y)
        for (int x = 0; x < grid.width; ++x)
            if (eligibleCell({x, y})) candidates.push_back({x, y});
    if (candidates.empty()) return beasts;

    std::unordered_set<int> usedCells;
    int totalWeight = 0;
    for (const auto* animal : eligible) totalWeight += speciesWeight(*animal);

    const int packCount = rng.rangeInt(1, 2);
    for (int pack = 0; pack < packCount &&
                      static_cast<int>(beasts.size()) < 4 && !candidates.empty();
         ++pack) {
        // Weighted species pick.
        int roll = rng.rangeInt(0, std::max(0, totalWeight - 1));
        const registry::AnimalDefinition* species = eligible.front();
        for (const auto* animal : eligible) {
            const int weight = speciesWeight(*animal);
            if (roll < weight) {
                species = animal;
                break;
            }
            roll -= weight;
        }
        const int packSize = std::clamp(
            rng.rangeInt(std::max(1, species->packMin), std::max(1, species->packMax)),
            1, 4 - static_cast<int>(beasts.size()));

        GridPoint leader = candidates[static_cast<std::size_t>(
            rng.rangeInt(0, static_cast<int>(candidates.size()) - 1))];
        if (usedCells.count(grid.index(leader.x, leader.y))) {
            bool found = false;
            for (const auto& cell : candidates) {
                if (!usedCells.count(grid.index(cell.x, cell.y))) {
                    leader = cell;
                    found = true;
                    break;
                }
            }
            if (!found) break;
        }

        for (int member = 0; member < packSize; ++member) {
            GridPoint cell = leader;
            if (member > 0) {
                bool placed = false;
                for (int attempt = 0; attempt < 12 && !placed; ++attempt) {
                    const GridPoint probe{
                        leader.x + rng.rangeInt(-2, 2),
                        leader.y + rng.rangeInt(-2, 2)};
                    if (eligibleCell(probe) &&
                        !usedCells.count(grid.index(probe.x, probe.y))) {
                        cell = probe;
                        placed = true;
                    }
                }
                if (!placed) {
                    for (const auto& candidate : candidates) {
                        if (!usedCells.count(grid.index(candidate.x, candidate.y))) {
                            cell = candidate;
                            placed = true;
                            break;
                        }
                    }
                    if (!placed) break;
                }
            }
            usedCells.insert(grid.index(cell.x, cell.y));
            WildBeast beast;
            beast.actorId = "beast:" + placeId + ":" +
                std::to_string(beasts.size());
            beast.placeId = placeId;
            beast.speciesId = species->id;
            beast.name = species->name;
            beast.kind = species->kind;
            beast.sprite = species->sprite;
            beast.profileId = species->profileId;
            beast.description = species->description;
            beast.tier = species->tier;
            beast.cell = cell;
            beast.packId = pack;
            beast.packIndex = member;
            beast.aggression = static_cast<float>(species->aggression);
            beast.fleeChance = static_cast<float>(species->fleeChance);
            beasts.push_back(std::move(beast));
        }
    }
    return beasts;
}

} // namespace terra::systems
