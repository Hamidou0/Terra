#include "WildernessDirector.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace terra::systems {
namespace {

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9E3779B97F4A7C15ull;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    return value ^ (value >> 31);
}

std::uint64_t hashString(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

double unit(std::uint64_t value) {
    return static_cast<double>(mix64(value) >> 11) *
        (1.0 / 9007199254740992.0);
}

int roundedCount(double value) {
    if (!std::isfinite(value) || value <= 0.0) return 0;
    return static_cast<int>(std::lround(value));
}

std::vector<std::string> habitatsForFamily(const std::string& family) {
    if (family == "verdant") return {"forest", "fields"};
    if (family == "earth") return {"cliffside", "fields"};
    if (family == "sky") return {"peak", "forest"};
    if (family == "arcane") return {"spirit_spring", "forest"};
    if (family == "water") return {"riverbank", "fields"};
    if (family == "peak") return {"peak", "cliffside"};
    if (family == "volcanic") return {"cliffside", "peak"};
    if (family == "blight") return {"cliffside", "forest"};
    if (family == "cave") return {"cave", "spirit_spring"};
    return {"forest", "fields"};
}

void collectPlacementCells(const WildernessArea& area, std::uint64_t salt,
                           std::vector<GridPoint>& out) {
    out.clear();
    for (const auto& lair : area.lairs)
        out.push_back({lair.x, lair.y});
    std::vector<GridPoint> cells;
    for (int y = 1; y < area.height - 1; ++y) {
        for (int x = 1; x < area.width - 1; ++x) {
            if (!area.reachable(x, y) || !area.walkable(x, y)) continue;
            if (x == area.entrance.x && y == area.entrance.y) continue;
            if (area.cell(x, y) && area.cell(x, y)->kind == WildernessCellKind::Camp)
                continue;
            cells.push_back({x, y});
        }
    }
    // Deterministic Fisher-Yates; day salt changes placement without changing
    // resource identities.
    for (std::size_t i = cells.size(); i > 1; --i) {
        const std::size_t j = static_cast<std::size_t>(
            mix64(salt ^ (static_cast<std::uint64_t>(i) * 0x9E3779B97F4A7C15ull)) % i);
        std::swap(cells[i - 1], cells[j]);
    }
    out.insert(out.end(), cells.begin(), cells.end());
}

const WildernessLair* chooseLairForBandit(const WildernessArea& area,
                                          const core::WildernessDirectorState& state,
                                          std::uint64_t salt) {
    std::vector<const WildernessLair*> open;
    for (const auto& lair : area.lairs)
        if (!WildernessDirector::isLairCleared(state, lair.id))
            open.push_back(&lair);
    if (open.empty()) {
        // No open lair: roaming bandits can still exist if pressure is high,
        // but clearing every lair removes the anchored camp context.
        return nullptr;
    }
    return open[static_cast<std::size_t>(mix64(salt) % open.size())];
}

} // namespace

void WildernessDirector::advanceToDay(core::WildernessDirectorState& state,
                                      long long day) {
    if (state.lastSimulatedDay < 0) {
        state.lastSimulatedDay = day;
        return;
    }
    const long long elapsed = std::max(0LL, day - state.lastSimulatedDay);
    if (elapsed > 0) {
        const double relax = std::pow(0.85, static_cast<double>(std::min(elapsed, 30LL)));
        state.banditPressure = 1.0 + (state.banditPressure - 1.0) * relax;
        state.beastPressure = 1.0 + (state.beastPressure - 1.0) * relax;
        state.travellerTraffic = 1.0 + (state.travellerTraffic - 1.0) * relax;
        state.resourcePressure = 1.0 + (state.resourcePressure - 1.0) * relax;
        state.lastSimulatedDay = day;
    }
    state.banditPressure = std::clamp(state.banditPressure, 0.05, 3.0);
    state.beastPressure = std::clamp(state.beastPressure, 0.05, 3.0);
    state.travellerTraffic = std::clamp(state.travellerTraffic, 0.05, 3.0);
    state.resourcePressure = std::clamp(state.resourcePressure, 0.05, 3.0);
}

double WildernessDirector::banditFactor(const core::WildernessDirectorState& state,
                                        const WildernessPopulationContext& context) {
    double factor = std::clamp(state.banditPressure, 0.0, 3.0);
    if (context.banditSuppressed) factor *= 0.15;
    if (context.townEventKind == "bandits") {
        factor *= 1.0 + 0.25 * std::max(1, std::clamp(context.townEventSeverity, 0, 3));
    } else if (context.townEventKind == "festival") {
        factor *= 0.75;
    } else if (context.townEventKind == "guards") {
        factor *= 0.6;
    }
    factor /= 1.0 + 0.45 * static_cast<double>(state.clearedLairIds.size());
    return std::max(0.0, factor);
}

double WildernessDirector::beastFactor(const core::WildernessDirectorState& state,
                                       const WildernessPopulationContext& context) {
    double factor = std::clamp(state.beastPressure, 0.0, 3.0);
    const bool night = context.hoursIntoDay < 5.0 || context.hoursIntoDay >= 20.0;
    if (night) factor *= 1.25;
    else if (context.hoursIntoDay >= 10.0 && context.hoursIntoDay < 16.0)
        factor *= 0.9;
    if (context.townEventKind == "beast") {
        factor *= 1.0 + 0.3 * std::max(1, std::clamp(context.townEventSeverity, 0, 3));
    } else if (context.townEventKind == "shortage") {
        factor *= 1.2;
    } else if (context.townEventKind == "festival") {
        factor *= 0.85;
    }
    return std::max(0.0, factor);
}

double WildernessDirector::travellerFactor(const core::WildernessDirectorState& state,
                                           const WildernessPopulationContext& context) {
    double factor = std::clamp(state.travellerTraffic, 0.0, 3.0);
    const bool night = context.hoursIntoDay < 5.0 || context.hoursIntoDay >= 20.0;
    if (night) factor *= 0.6;
    if (context.townEventKind == "festival" ||
        context.townEventKind == "merchant") {
        factor *= 1.5 + 0.15 * std::clamp(context.townEventSeverity, 0, 3);
    } else if (context.townEventKind == "epidemic") {
        factor *= 0.45;
    } else if (context.townEventKind == "bandits") {
        factor *= 0.7;
    }
    return std::max(0.0, factor);
}

WildernessPopulationCounts WildernessDirector::expectedCounts(
        const WildernessArea& area, const registry::BiomeDefinition*,
        const WildernessPopulationContext& context,
        const core::WildernessDirectorState& state) {
    const double sizeFactor = std::clamp(
        (static_cast<double>(area.width) * static_cast<double>(area.height)) /
            1200.0, 0.5, 4.0);
    WildernessPopulationCounts counts;
    counts.bandits = roundedCount(kBaselineBandits * sizeFactor *
        banditFactor(state, context));
    counts.beasts = roundedCount(kBaselineBeasts * sizeFactor *
        beastFactor(state, context));
    counts.travellers = area.layer == "surface"
        ? roundedCount(kBaselineTravellers * sizeFactor *
            travellerFactor(state, context))
        : 0;
    for (const auto& node : area.resources) {
        const bool available = resourceAvailable(state, node, context.day);
        if (node.hidden) {
            if (available) ++counts.hiddenResources;
        } else if (available) {
            ++counts.visibleResources;
        }
    }
    return counts;
}

std::vector<WildernessActor> WildernessDirector::placeActors(
        const WildernessArea& area, const registry::GameDataRegistry& data,
        const WildernessPopulationContext& context,
        const core::WildernessDirectorState& state) {
    std::vector<WildernessActor> actors;
    const auto counts = expectedCounts(area, data.biome(area.biomeId), context, state);
    if (counts.bandits + counts.beasts + counts.travellers <= 0) return actors;
    const std::uint64_t salt = mix64(area.seed ^
        (static_cast<std::uint64_t>(context.day) * 0x9E3779B97F4A7C15ull) ^
        hashString(area.id + "|actors"));
    std::vector<GridPoint> cells;
    collectPlacementCells(area, salt, cells);
    if (cells.empty()) return actors;
    std::size_t cursor = 0;
    const auto nextCell = [&cells, &cursor](GridPoint& out) {
        if (cursor >= cells.size()) return false;
        out = cells[cursor++];
        return true;
    };

    // Eligible animals for the biome family and ambient Qi.
    const auto* biome = data.biome(area.biomeId);
    const std::string family = biome != nullptr ? biome->family : "verdant";
    const auto habitats = habitatsForFamily(family);
    std::vector<const registry::AnimalDefinition*> eligible;
    for (const auto& animal : data.animals()) {
        if (animal.sprite.empty() || data.enemy(animal.profileId) == nullptr) continue;
        if (animal.minAmbient > context.ambientQi + 1.0e-9) continue;
        bool habitat = false;
        for (const auto& kind : habitats)
            if (std::find(animal.habitats.begin(), animal.habitats.end(), kind) !=
                animal.habitats.end())
                habitat = true;
        if (habitat) eligible.push_back(&animal);
    }
    if (eligible.empty()) {
        for (const auto& animal : data.animals())
            if (!animal.sprite.empty() && data.enemy(animal.profileId) != nullptr)
                eligible.push_back(&animal);
    }

    for (int i = 0; i < counts.bandits; ++i) {
        GridPoint point;
        if (!nextCell(point)) break;
        WildernessActor actor;
        actor.kind = "bandit";
        actor.id = "bandit:" + area.id + ":" + std::to_string(i);
        actor.name = i == 0 ? "Road Bandit" : "Bandit Scout";
        actor.profileId = "road_bandit";
        actor.hostile = true;
        actor.x = point.x;
        actor.y = point.y;
        if (const auto* lair = chooseLairForBandit(area, state,
                salt ^ static_cast<std::uint64_t>(i) * 0x12345ull))
            actor.lairId = lair->id;
        actors.push_back(std::move(actor));
    }
    for (int i = 0; i < counts.beasts; ++i) {
        GridPoint point;
        if (!nextCell(point)) break;
        const registry::AnimalDefinition* animal = eligible.empty() ? nullptr
            : eligible[static_cast<std::size_t>(mix64(salt ^
                (static_cast<std::uint64_t>(i + 17) * 0x51ED270Bull)) %
                eligible.size())];
        WildernessActor actor;
        actor.kind = "beast";
        actor.id = "beast:" + area.id + ":" + std::to_string(i);
        actor.speciesId = animal != nullptr ? animal->id : "wild_beast";
        actor.name = animal != nullptr ? animal->name : "Wild Beast";
        actor.profileId = animal != nullptr ? animal->profileId : "wild_beast";
        actor.hostile = animal != nullptr && animal->aggression >= 0.35;
        actor.x = point.x;
        actor.y = point.y;
        actors.push_back(std::move(actor));
    }
    for (int i = 0; i < counts.travellers; ++i) {
        GridPoint point;
        if (!nextCell(point)) break;
        WildernessActor actor;
        actor.kind = "traveller";
        actor.id = "traveller:" + area.id + ":" + std::to_string(i);
        actor.name = "Lone Traveller";
        actor.profileId = "lone_traveler";
        actor.hostile = false;
        actor.x = point.x;
        actor.y = point.y;
        actors.push_back(std::move(actor));
    }
    return actors;
}

void WildernessDirector::recordBanditDefeat(core::WildernessDirectorState& state) {
    state.banditPressure = std::clamp(state.banditPressure * 0.85, 0.05, 3.0);
}

void WildernessDirector::recordLairCleared(core::WildernessDirectorState& state,
                                           const std::string& lairId) {
    if (lairId.empty()) return;
    if (std::find(state.clearedLairIds.begin(), state.clearedLairIds.end(),
            lairId) == state.clearedLairIds.end()) {
        state.clearedLairIds.push_back(lairId);
        state.banditPressure = std::clamp(state.banditPressure * 0.70, 0.05, 3.0);
    }
}

bool WildernessDirector::isLairCleared(const core::WildernessDirectorState& state,
                                       const std::string& lairId) {
    return std::find(state.clearedLairIds.begin(),
                     state.clearedLairIds.end(), lairId) !=
        state.clearedLairIds.end();
}

void WildernessDirector::recordBeastHunt(core::WildernessDirectorState& state) {
    state.beastPressure = std::clamp(state.beastPressure * 0.88, 0.05, 3.0);
}

void WildernessDirector::recordHarvest(core::WildernessDirectorState& state,
                                       const std::string& nodeId,
                                       long long day) {
    if (nodeId.empty()) return;
    state.harvestedResourceNodes[nodeId] = day;
    state.resourcePressure = std::clamp(state.resourcePressure * 0.97, 0.05, 3.0);
}

bool WildernessDirector::resourceAvailable(const core::WildernessDirectorState& state,
                                           const WildernessResourceNode& node,
                                           long long day) {
    const auto found = state.harvestedResourceNodes.find(node.nodeId);
    if (found == state.harvestedResourceNodes.end()) return true;
    return day - found->second >= std::max(1, node.regrowDays);
}

} // namespace terra::systems
