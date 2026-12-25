#include "app/GameSession.h"
#include "systems/FireSystem.h"
#include "app/GameSessionInternal.h"

#include "systems/BodySpeed.h"
#include "systems/InformationEngine.h"
#include "systems/LootEngine.h"
#include "systems/MethodAlignment.h"
#include "systems/GatheringResolver.h"
#include "systems/NpcSimulationEngine.h"
#include "systems/NpcSocialEngine.h"
#include "systems/OrganizationSystem.h"
#include "systems/SocietyEngine.h"
#include "systems/WildsMapEngine.h"
#include "systems/TownLayoutEngine.h"
#include "systems/SaveManager.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <unordered_map>
#include <map>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <random>
#include <set>
#include <utility>

namespace terra::app {
namespace {

systems::WildernessPopulationContext populationContextFor(
        const core::GameState& state, const systems::WildernessArea& area,
        const registry::GameDataRegistry& data) {
    systems::WildernessPopulationContext context;
    context.day = state.world.day;
    context.hoursIntoDay = state.hoursIntoDay;
    const std::string townId = area.townId.empty() ? state.currentTownId : area.townId;
    if (const auto pulse = state.townPulse.find(townId); pulse != state.townPulse.end()) {
        context.townEventKind = pulse->second.activeEventKind;
        context.townEventSeverity = pulse->second.eventSeverity;
        context.banditSuppressed = pulse->second.banditSuppressedUntilDay > 0 &&
            state.world.day <= pulse->second.banditSuppressedUntilDay;
    }
    if (const auto* biome = data.biome(area.biomeId))
        context.ambientQi = biome->qiMaximum;
    return context;
}

bool parseLocalAreaId(const std::string& id, std::string& townId, int& x, int& y,
                      std::string& layer) {
    if (id.rfind("local:", 0) != 0) return false;
    const std::string rest = id.substr(6);
    const std::size_t p1 = rest.find(':');
    if (p1 == std::string::npos) return false;
    const std::size_t p2 = rest.find(':', p1 + 1);
    if (p2 == std::string::npos) return false;
    const std::size_t p3 = rest.find(':', p2 + 1);
    if (p3 == std::string::npos) return false;
    try {
        townId = rest.substr(0, p1);
        x = std::stoi(rest.substr(p1 + 1, p2 - p1 - 1));
        y = std::stoi(rest.substr(p2 + 1, p3 - p2 - 1));
        layer = rest.substr(p3 + 1);
    } catch (...) {
        return false;
    }
    return !layer.empty();
}

} // namespace

double GameSession::ambientForTown(const std::string& townId) const {
    const auto* town = townEngine_.town(townId);
    return town ? std::max(0.0, town->ambientQi) : 1.0;
}

const registry::LocationDefinition* GameSession::currentLocation() const {
    if (state_.currentLocationId.empty()) return nullptr;
    const auto* location = data_.location(state_.currentLocationId);
    return location && location->townId == state_.currentTownId ? location : nullptr;
}

const systems::WorldRegion& GameSession::worldRegion() const {
    const std::string key = state_.worldRegionTownId;
    if (worldRegionCacheKey_ == key && !worldRegionCache_.cells.empty())
        return worldRegionCache_;

    std::vector<systems::WorldCellAnchor> anchors;
    for (const auto& node : travelMapNodes()) {
        if (node.kind != "town" && node.kind != "location" &&
            node.kind != "waystation")
            continue;
        // Generated route resthouses (way_*) are abstract road stops on the
        // Routes map, not permanent regional-grid anchors. Keeping them out
        // of the 25x19 anchor set preserves walkable coverage capacity while
        // authored waystations (midway/cloudpass) remain hazard-free anchors.
        if (node.id.rfind("way_", 0) == 0) continue;
        systems::WorldCellAnchor anchor;
        anchor.x = node.gridX;
        anchor.y = node.gridY;
        anchor.id = node.id;
        anchor.kind = node.kind;
        anchor.townId = node.townId;
        anchors.push_back(std::move(anchor));
    }
    const std::uint64_t seed = systems::LootEngine::seedFor(
        "world_region|" + state_.worldRegionTownId, 0, 0);
    worldRegionCache_ = systems::WorldRegionEngine::build(data_,
        state_.worldRegionTownId, 0, seed, anchors);
    worldRegionCacheKey_ = key;
    return worldRegionCache_;
}

const systems::WorldCell* GameSession::worldCellAt(int x, int y) const {
    return worldRegion().cell(x, y);
}

const systems::WorldCell* GameSession::currentWorldCell() const {
    const int x = state_.inLocalArea ? state_.localAreaX : state_.worldGridX;
    const int y = state_.inLocalArea ? state_.localAreaY : state_.worldGridY;
    return worldCellAt(x, y);
}

const systems::LocalArea& GameSession::localArea() const {
    const std::string townId = state_.localAreaTownId.empty()
        ? state_.currentTownId : state_.localAreaTownId;
    const int x = state_.localAreaX;
    const int y = state_.localAreaY;
    std::string layer = state_.localAreaLayer.empty() ? "surface"
        : state_.localAreaLayer;
    const std::string key = townId + "|" + std::to_string(x) + "|" +
        std::to_string(y) + "|" + layer + "|" + state_.localAreaBiomeId;
    if (localAreaCacheKey_ == key && !localAreaCache_.cells.empty())
        return localAreaCache_;

    const auto* worldCell = worldCellAt(x, y);
    std::string biomeId = state_.localAreaBiomeId;
    std::string caveBiome;
    std::string peakBiome;
    if (worldCell != nullptr) {
        caveBiome = worldCell->caveBiome;
        peakBiome = worldCell->peakBiome;
        if (layer == "cave")
            biomeId = caveBiome.empty() ? "crystal_cavern" : caveBiome;
        else if (layer == "peak")
            biomeId = peakBiome.empty() ? "moonlit_summit" : peakBiome;
        else if (biomeId.empty())
            biomeId = worldCell->biomeId;
    }
    if (biomeId.empty() || data_.biome(biomeId) == nullptr)
        biomeId = "river_meadow";
    const std::uint64_t seed = systems::LootEngine::seedFor(
        "local_area|" + townId + "|" + std::to_string(x) + "|" +
            std::to_string(y) + "|" + layer, 0, 0);
    const std::string localCaveBiome = worldCell != nullptr && worldCell->caveAccess
        ? worldCell->caveBiome : std::string{};
    const std::string localPeakBiome = worldCell != nullptr && worldCell->peakAccess
        ? worldCell->peakBiome : std::string{};
    localAreaCache_ = systems::LocalAreaEngine::generate(data_, townId, x, y,
        biomeId, layer, seed, localCaveBiome, localPeakBiome, &catalog_, &balance_);
    localAreaCacheKey_ = key;
    return localAreaCache_;
}

bool GameSession::hasWildernessArea() const {
    return state_.inLocalArea || currentLocation() != nullptr;
}

systems::GatherEnvironment GameSession::gatherEnvironmentFor(
        const std::string& townId) const {
    systems::GatherEnvironment environment;
    environment.weather = weatherKindFor(townId);
    environment.season = systems::GatheringResolver::seasonNameForDay(state_.world.day);
    environment.day = state_.world.day;
    environment.divineSense = core::effectiveAttributeValue(character(), "divine_sense");
    environment.allowHidden = true;
    return environment;
}

const systems::WildernessArea& GameSession::currentWildernessArea() const {
    if (!hasWildernessArea()) {
        static const systems::WildernessArea empty;
        return empty;
    }
    std::string key;
    systems::WildernessAreaSpec spec;
    if (state_.inLocalArea) {
        const std::string townId = state_.localAreaTownId.empty()
            ? state_.currentTownId : state_.localAreaTownId;
        const int x = state_.localAreaX;
        const int y = state_.localAreaY;
        const std::string layer = state_.localAreaLayer.empty() ? "surface"
            : state_.localAreaLayer;
        key = "local|" + townId + "|" + std::to_string(x) + "|" +
            std::to_string(y) + "|" + layer + "|" + state_.localAreaBiomeId;
        const auto* worldCell = worldCellAt(x, y);
        std::string biomeId = state_.localAreaBiomeId;
        std::string caveBiome;
        std::string peakBiome;
        if (worldCell != nullptr) {
            caveBiome = worldCell->caveBiome;
            peakBiome = worldCell->peakBiome;
            if (layer == "cave")
                biomeId = caveBiome.empty() ? "crystal_cavern" : caveBiome;
            else if (layer == "peak")
                biomeId = peakBiome.empty() ? "moonlit_summit" : peakBiome;
            else if (biomeId.empty())
                biomeId = worldCell->biomeId;
        }
        if (biomeId.empty() || data_.biome(biomeId) == nullptr)
            biomeId = "river_meadow";
        const std::string localCaveBiome = worldCell != nullptr && worldCell->caveAccess
            ? worldCell->caveBiome : std::string{};
        const std::string localPeakBiome = worldCell != nullptr && worldCell->peakAccess
            ? worldCell->peakBiome : std::string{};
        const auto environment = gatherEnvironmentFor(townId);
        spec = systems::WildernessEngine::specForLocal(data_, townId, x, y,
            biomeId, layer, localCaveBiome, localPeakBiome, &catalog_, &balance_,
            &environment);
    } else {
        const auto* location = currentLocation();
        if (location == nullptr) {
            static const systems::WildernessArea empty;
            return empty;
        }
        key = "wilds|" + location->id + "|" + location->townId;
        const auto environment = gatherEnvironmentFor(location->townId);
        spec = systems::WildernessEngine::specForLocation(*location, data_,
            &catalog_, &balance_, &environment);
    }
    if (wildernessAreaCacheKey_ == key && !wildernessAreaCache_.cells.empty())
        return wildernessAreaCache_;
    wildernessAreaCache_ = systems::WildernessEngine::generate(data_, spec);
    wildernessAreaCacheKey_ = key;
    if (wildernessRevealAreaId_ != wildernessAreaCache_.id) {
        revealedResourceIds_.clear();
        wildernessRevealAreaId_ = wildernessAreaCache_.id;
    }
    return wildernessAreaCache_;
}

const systems::WildernessArea& GameSession::currentWildernessArea() {
    const auto& area = static_cast<const GameSession*>(this)->currentWildernessArea();
    if (!area.id.empty()) {
        auto [it, inserted] = state_.wildernessDirectors.try_emplace(area.id);
        (void)inserted;
        systems::WildernessDirector::advanceToDay(it->second, state_.world.day);
    }
    return area;
}

bool GameSession::isResourceRevealed(const std::string& nodeId) const {
    return revealedResourceIds_.contains(nodeId);
}

void GameSession::clearWildernessReveal() {
    revealedResourceIds_.clear();
    wildernessRevealAreaId_.clear();
}

bool GameSession::divineSenseScan(std::string& message) {
    if (!hasWildernessArea()) {
        message = "There is no wilderness here to scan.";
        return false;
    }
    const auto& area = currentWildernessArea();
    const registry::TechniqueDefinition* scanTech = nullptr;
    for (const auto& skillId : character().learnedCombatSkills) {
        const auto* candidate = data_.technique(skillId);
        if (candidate == nullptr || candidate->explorationKind != "divine_scan") continue;
        if (!techniqueProgression_.skillAvailability(character(), *candidate).usable) continue;
        if (scanTech == nullptr || candidate->scanRadius > scanTech->scanRadius ||
            (candidate->scanRadius == scanTech->scanRadius &&
             candidate->scanPower > scanTech->scanPower))
            scanTech = candidate;
    }
    if (scanTech == nullptr) {
        message = "You know no usable Divine Sense scan technique.";
        return false;
    }
    if (!needsEngine_.spendDivineSense(character(), scanTech->divineSenseCost)) {
        message = "Divine Sense is exhausted; the scan cannot be used.";
        return false;
    }
    int px = state_.inLocalArea ? state_.localPlayerX : state_.wildsPlayerX;
    int py = state_.inLocalArea ? state_.localPlayerY : state_.wildsPlayerY;
    if (!state_.inLocalArea &&
        (px < 0 || py < 0 || state_.wildsPlayerLocationId != state_.currentLocationId)) {
        px = area.entrance.x;
        py = area.entrance.y;
    }
    int revealedNow = 0;
    const double radius = std::max(0.0, scanTech->scanRadius);
    for (const auto& node : area.resources) {
        if (!node.hidden || revealedResourceIds_.contains(node.nodeId)) continue;
        if (std::find(node.revealChannels.begin(), node.revealChannels.end(),
                "divine") == node.revealChannels.end())
            continue;
        if (node.minDivineSense > 0 &&
            core::effectiveAttributeValue(character(), "divine_sense") + 1.0e-9 <
                node.minDivineSense)
            continue;
        const double dx = static_cast<double>(node.x - px);
        const double dy = static_cast<double>(node.y - py);
        const double distance = std::sqrt(dx * dx + dy * dy);
        const double effectiveRadius = std::min(radius, node.revealRadius > 0.0
            ? node.revealRadius : radius);
        if (distance > effectiveRadius + 1.0e-9) continue;
        const double falloff = radius > 0.0
            ? 1.0 - 0.5 * std::clamp(distance / radius, 0.0, 1.0) : 1.0;
        if (scanTech->scanPower * falloff + 1.0e-9 < node.detectionDifficulty)
            continue;
        revealedResourceIds_.insert(node.nodeId);
        ++revealedNow;
    }
    message = revealedNow > 0
        ? "Divine Sense sweeps the area and reveals " + std::to_string(revealedNow) +
            " hidden resource" + (revealedNow == 1 ? "" : "s") + "."
        : "Divine Sense sweeps the area but finds no hidden resources in reach.";
    recordEvent(core::DomainEventType::World, message);
    return true;
}

std::vector<systems::WildernessActor> GameSession::currentWildernessActors() const {
    const auto& area = static_cast<const GameSession*>(this)->currentWildernessArea();
    if (area.id.empty()) return {};
    core::WildernessDirectorState baseline;
    const core::WildernessDirectorState* director = &baseline;
    if (const auto found = state_.wildernessDirectors.find(area.id);
        found != state_.wildernessDirectors.end())
        director = &found->second;
    const auto context = populationContextFor(state_, area, data_);
    auto actors = systems::WildernessDirector::placeActors(area, data_, context, *director);
    actors.erase(std::remove_if(actors.begin(), actors.end(),
        [this](const auto& actor) {
            return defeatedWildernessActors_.contains(actor.id);
        }), actors.end());
    std::vector<systems::WildernessMoverSeed> seeds;
    seeds.reserve(actors.size());
    for (const auto& actor : actors) {
        double secondsPerCell = 2.1;
        if (actor.kind == "beast") secondsPerCell = 2.45;
        else if (actor.kind == "traveller") secondsPerCell = 1.85;
        else if (actor.kind == "bandit") secondsPerCell = 2.05;
        seeds.push_back({actor.id, {actor.x, actor.y}, secondsPerCell});
    }
    // sync() preserves individual roam states while the area is unchanged,
    // drops defeated actors, and resets when the wilderness identity changes.
    wildernessMotion_.sync(area, seeds);
    for (auto& actor : actors) {
        if (!wildernessMotion_.contains(actor.id)) continue;
        const systems::GridPoint live = wildernessMotion_.nearestCell(actor.id);
        actor.x = live.x;
        actor.y = live.y;
    }
    return actors;
}

void GameSession::advanceWildernessMotion(double seconds) {
    if (!hasWildernessArea()) return;
    (void)currentWildernessActors(); // ensures the current roster is synced
    wildernessMotion_.advance(seconds);
}

bool GameSession::wildernessActorVisualPosition(const std::string& actorId,
                                                double& gridX, double& gridY) const {
    if (!wildernessMotion_.visualPosition(actorId, gridX, gridY)) return false;
    return true;
}

bool GameSession::beginWildernessBanditEncounter(const std::string& actorId,
                                                 std::string& message) {
    if (pendingBattle_.active) {
        message = "Resolve the current encounter first.";
        return false;
    }
    const auto& area = currentWildernessArea();
    if (area.id.empty()) {
        message = "There is no wilderness here.";
        return false;
    }
    systems::GridPoint playerCell;
    if (!currentPlayerMapCell(playerCell)) {
        message = "There is nowhere to stand here.";
        return false;
    }
    for (const auto& actor : currentWildernessActors()) {
        if (actor.id != actorId || actor.kind != "bandit") continue;
        if (std::abs(actor.x - playerCell.x) + std::abs(actor.y - playerCell.y) > 1) {
            message = "Move within one square of " + actor.name + " before attacking.";
            return false;
        }
        const auto* profile = data_.enemy(actor.profileId.empty()
            ? std::string{"road_bandit"} : actor.profileId);
        if (profile == nullptr) profile = data_.enemy("road_bandit");
        if (profile == nullptr) {
            message = "That bandit has no combat profile.";
            return false;
        }
        auto opponent = makeProfileEnemy(*profile, 0,
            static_cast<unsigned>(systems::LootEngine::seedFor(
                "wild_bandit|" + actor.id, state_.world.day, 0) & 0xffffffffull));
        opponent.name = actor.name;
        queuePendingBattle(std::move(opponent), "wild_bandit", profile->id, actor.id);
        pendingBattle_.actorId = actor.id;
        pendingBattle_.placeId = area.id;
        pendingBattle_.lairId = actor.lairId;
        pendingBattle_.enemyProfileId = profile->id;
        message = actor.name + " blocks the way and reaches for a weapon.";
        return true;
    }
    message = "That bandit is no longer here.";
    return false;
}

bool GameSession::gatherWorldResource(const std::string& nodeId,
                                      std::string& message) {
    if (!hasWildernessArea()) {
        message = "There is no wilderness resource here.";
        return false;
    }
    if (state_.activity.active) {
        message = "Stop the current activity first.";
        return false;
    }
    const auto& area = currentWildernessArea();
    const auto found = std::find_if(area.resources.begin(), area.resources.end(),
        [&nodeId](const auto& node) { return node.nodeId == nodeId; });
    if (found == area.resources.end()) {
        message = "That resource node is not here.";
        return false;
    }
    if (found->hidden && !isResourceRevealed(found->nodeId)) {
        message = "There is nothing visible there.";
        return false;
    }
    if (found->toolTierMin > 0 && !found->toolCategory.empty()) {
        const std::string slot = "tool_" + found->toolCategory;
        double toolTier = -1.0;
        if (const auto equipped = character().inventory.equipmentSlots.find(slot);
            equipped != character().inventory.equipmentSlots.end()) {
            const core::InventoryStack* stack = nullptr;
            for (const auto& candidate : character().inventory.stacks)
                if (candidate.itemId == equipped->second ||
                    candidate.instanceId == equipped->second) {
                    stack = &candidate;
                    break;
                }
            if (stack != nullptr) {
                if (const auto def = items_.items().find(stack->itemId);
                    def != items_.items().end())
                    toolTier = def->second.tier;
            }
        }
        if (toolTier + 1.0e-9 < found->toolTierMin) {
            message = "This resource needs a tier-" + std::to_string(found->toolTierMin) +
                " " + found->toolCategory + " tool.";
            return false;
        }
    }
    const double harvestPressure = systems::GatheringResolver::pressureFor(
        state_, area.id, found->nodeId);
    auto& director = state_.wildernessDirectors[area.id];
    if (!systems::WildernessDirector::resourceAvailable(director, *found,
            state_.world.day)) {
        message = "That node has been harvested recently and is regrowing.";
        return false;
    }
    int px = state_.inLocalArea ? state_.localPlayerX : state_.wildsPlayerX;
    int py = state_.inLocalArea ? state_.localPlayerY : state_.wildsPlayerY;
    if (!state_.inLocalArea &&
        (px < 0 || py < 0 || state_.wildsPlayerLocationId != state_.currentLocationId)) {
        px = area.entrance.x;
        py = area.entrance.y;
    }
    if (std::abs(px - found->x) + std::abs(py - found->y) > 1) {
        message = "Walk next to that resource first.";
        return false;
    }
    const auto* location = state_.inLocalArea ? nullptr : currentLocation();
    bool handledByActivity = false;
    if (location != nullptr && found->kind != "hive") {
        const auto locationResources =
            activityEngine_.resolveLocationResources(*location);
        const bool configuredLocationResource = std::any_of(
            locationResources.begin(), locationResources.end(),
            [&found](const auto& resource) { return resource.itemId == found->itemId; });
        if (configuredLocationResource) {
            core::Command command;
            command.type = core::CommandType::BeginActivity;
            command.activityKind = core::ActivityKind::Gather;
            command.targetId = location->id + "|" + found->itemId;
            command.locationId = location->id;
            command.amount = 2.0;
            const auto result = execute(command);
            message = result.message;
            if (!result.success) return false;
            systems::WildernessDirector::recordHarvest(director, found->nodeId,
                                                       state_.world.day);
            systems::GatheringResolver::recordHarvest(state_, area.id, found->nodeId, 1.0);
            state_.nodeHarvests[found->nodeId + "@" +
                std::to_string(state_.world.day)] += 1;
            handledByActivity = true;
            return true;
        }
    }
    if (found->kind == "hive" && location != nullptr) {
        core::Command command;
        command.type = core::CommandType::TendHive;
        command.targetId = location->id;
        const auto result = execute(command);
        message = result.message;
        if (!result.success) return false;
        systems::WildernessDirector::recordHarvest(director, found->nodeId,
                                                   state_.world.day);
        systems::GatheringResolver::recordHarvest(state_, area.id, found->nodeId, 1.0);
        return true;
    }
    (void)handledByActivity;
    // Unified local/biome node interaction. Rewards mirror the existing
    // ScavengeLocal activity path (2h, environment attunement, loot pile).
    int quantity = area.layer == "cave" ? 2 : 1;
    if (harvestPressure >= 2.0) quantity = std::max(1, quantity - 1);
    if (found->kind == "mine") {
        const auto slotIt = character().inventory.equipmentSlots.find("tool_mining");
        const bool hasPick = slotIt != character().inventory.equipmentSlots.end() &&
            character().inventory.stackFor(slotIt->second) != nullptr;
        if (!hasPick) quantity = std::max(1, quantity / 2);
    }
    advanceHours(2.0);
    awardEnvironmentAttunement(2.0);
    addGatheredLoot(found->itemId, quantity, "Gathered from " + area.name);
    systems::WildernessDirector::recordHarvest(director, found->nodeId,
                                               state_.world.day);
    systems::GatheringResolver::recordHarvest(state_, area.id, found->nodeId, 1.0);
    state_.nodeHarvests[found->nodeId + "@" +
        std::to_string(state_.world.day)] += 1;
    message = "You gather " + std::to_string(quantity) + "x " + found->itemId +
        " from " + area.name + ".";
    recordEvent(core::DomainEventType::Item, message);
    return true;
}

bool GameSession::hasAdjacentWater(int* waterX, int* waterY) const {
    if (!hasWildernessArea()) return false;
    const auto& area = static_cast<const GameSession*>(this)->currentWildernessArea();
    if (area.id.empty()) return false;
    int px = 0;
    int py = 0;
    if (state_.inLocalArea) {
        px = state_.localPlayerX;
        py = state_.localPlayerY;
    } else {
        if (state_.wildsPlayerX >= 0 && state_.wildsPlayerY >= 0 &&
            state_.wildsPlayerLocationId == state_.currentLocationId) {
            px = state_.wildsPlayerX;
            py = state_.wildsPlayerY;
        } else {
            px = area.entrance.x;
            py = area.entrance.y;
        }
    }
    static constexpr int kDx[] = {1, -1, 0, 0};
    static constexpr int kDy[] = {0, 0, 1, -1};
    for (int i = 0; i < 4; ++i) {
        const int wx = px + kDx[i];
        const int wy = py + kDy[i];
        const auto* cell = area.cell(wx, wy);
        if (cell == nullptr || cell->kind != systems::WildernessCellKind::Water) continue;
        if (waterX != nullptr) *waterX = wx;
        if (waterY != nullptr) *waterY = wy;
        return true;
    }
    return false;
}

bool GameSession::fishAtWater(std::string& message) {
    if (!hasWildernessArea()) {
        message = "There is no water here to fish.";
        return false;
    }
    if (state_.activity.active) {
        message = "Stop the current activity before fishing.";
        return false;
    }
    if (sparringBoutActive_) {
        message = "You cannot fish during a bout.";
        return false;
    }
    int waterX = -1;
    int waterY = -1;
    if (!hasAdjacentWater(&waterX, &waterY)) {
        message = "Stand beside a water tile to fish.";
        return false;
    }
    auto& area = currentWildernessArea();
    if (area.id.empty()) {
        message = "There is no water here to fish.";
        return false;
    }
    registry::ResourceNodeDefinition profile;
    profile.itemId = "fresh_fish";
    profile.attribute = "dexterity";
    profile.abundance = 1.0;
    profile.toolCategory = "fishing";
    if (const auto* location = currentLocation()) {
        const auto resources = activityEngine_.resolveLocationResources(*location);
        for (const auto& resource : resources) {
            if (resource.toolCategory != "fishing") continue;
            profile = resource;
            break;
        }
    }
    const auto itemIt = items_.items().find(profile.itemId);
    if (itemIt == items_.items().end()) {
        message = "There is nothing biting here.";
        return false;
    }
    systems::WildernessResourceNode spot;
    spot.nodeId = systems::WildernessEngine::resourceNodeId(
        area.id, waterX, waterY, profile.itemId);
    spot.itemId = profile.itemId;
    spot.label = profile.itemId;
    spot.kind = "fish";
    spot.x = waterX;
    spot.y = waterY;
    spot.abundance = profile.abundance;
    spot.regrowDays = 1;
    auto& director = state_.wildernessDirectors[area.id];
    systems::WildernessDirector::advanceToDay(director, state_.world.day);
    if (!systems::WildernessDirector::resourceAvailable(director, spot, state_.world.day)) {
        message = "The fish here have scattered; try another shore or come back tomorrow.";
        return false;
    }
    core::ActivityState gatherState;
    gatherState.active = true;
    gatherState.kind = core::ActivityKind::Gather;
    gatherState.targetId = "water|" + profile.itemId;
    gatherState.totalHours = 2;
    gatherState.hiveLevel = 1;
    gatherState.gatherYieldMultiplier = 1.0;
    const std::string weather = weatherKindFor(state_.currentTownId);
    if ((weather == "rain" || weather == "storm") && profile.itemId == "fresh_fish") {
        gatherState.gatherYieldMultiplier = weather == "storm" ? 1.75 : 1.5;
    } else if (weather == "snow" && itemIt->second.category == "ingredient") {
        gatherState.gatherYieldMultiplier = 0.5;
    }
    const int harvestedToday = state_.nodeHarvests[spot.nodeId + "@" +
        std::to_string(state_.world.day)];
    gatherState.gatherDepletionFactor = 1.0 / (1.0 + 0.5 * harvestedToday);
    std::vector<systems::GatheredYield> yields;
    for (int hour = 0; hour < 2; ++hour) {
        const auto step = activityEngine_.gatherHour(character(), gatherState,
            profile.itemId, profile, currentAmbientDensity(), currentElementalFactor());
        if (!step.success) {
            message = step.message;
            return false;
        }
        for (const auto& yield : step.gathered) {
            bool found = false;
            for (auto& existing : yields) {
                if (existing.itemId != yield.itemId) continue;
                existing.quantity += yield.quantity;
                found = true;
                break;
            }
            if (!found) yields.push_back(yield);
        }
    }
    advanceHours(2.0);
    awardEnvironmentAttunement(2.0);
    int totalCaught = 0;
    for (const auto& yield : yields) {
        if (yield.quantity <= 0) continue;
        totalCaught += yield.quantity;
        addGatheredLoot(yield.itemId, yield.quantity, "Fished from " + area.name);
    }
    systems::WildernessDirector::recordHarvest(director, spot.nodeId, state_.world.day);
    systems::GatheringResolver::recordHarvest(state_, area.id, spot.nodeId, 1.0);
    state_.nodeHarvests[spot.nodeId + "@" + std::to_string(state_.world.day)] += 1;
    if (totalCaught > 0) {
        message = "You fish the shallows for 2 hours: " + std::to_string(totalCaught) +
            "x " + itemIt->second.name + " await in your loot pile.";
    } else {
        message = "You fish the shallows for 2 hours, but nothing whole is caught yet.";
    }
    recordEvent(core::DomainEventType::Item, message);
    return true;
}

bool GameSession::engageWorldActor(const std::string& actorId,
                                   std::string& message) {
    if (pendingBattle_.active) {
        message = "Resolve the current encounter first.";
        return false;
    }
    const auto& area = currentWildernessArea();
    if (area.id.empty()) {
        message = "There is no wilderness actor here.";
        return false;
    }
    systems::GridPoint playerCell;
    if (!currentPlayerMapCell(playerCell)) {
        message = "There is nowhere to stand here.";
        return false;
    }
    for (const auto& actor : currentWildernessActors()) {
        if (actor.id != actorId) continue;
        if (std::abs(actor.x - playerCell.x) + std::abs(actor.y - playerCell.y) > 1) {
            message = "Move within one square of " + actor.name + " before attacking.";
            return false;
        }
        if (actor.kind == "bandit")
            return beginWildernessBanditEncounter(actorId, message);
        if (actor.kind == "beast") {
            const auto* profile = data_.enemy(actor.profileId);
            if (profile == nullptr) profile = data_.enemy("wild_beast");
            if (profile == nullptr) {
                message = "That beast has no combat profile.";
                return false;
            }
            auto opponent = makeProfileEnemy(*profile, 0,
                static_cast<unsigned>(systems::LootEngine::seedFor(
                    "wild_actor|" + actor.id, state_.world.day, 0) & 0xffffffffull));
            opponent.name = actor.name;
            queuePendingBattle(std::move(opponent), "wild_beast", profile->id,
                actor.id);
            pendingBattle_.actorId = actor.id;
            pendingBattle_.placeId = area.id;
            pendingBattle_.enemyProfileId = profile->id;
            message = actor.name + " turns to face you.";
            return true;
        }
        message = actor.name + " is not hostile.";
        return false;
    }
    message = "That actor is no longer here.";
    return false;
}

bool GameSession::assaultWildernessLair(const std::string& lairId,
                                        std::string& message) {
    if (pendingBattle_.active) {
        message = "Resolve the current encounter first.";
        return false;
    }
    const auto& area = currentWildernessArea();
    const auto found = std::find_if(area.lairs.begin(), area.lairs.end(),
        [&lairId](const auto& lair) { return lair.id == lairId; });
    if (found == area.lairs.end()) {
        message = "No such lair exists here.";
        return false;
    }
    auto& director = state_.wildernessDirectors[area.id];
    if (systems::WildernessDirector::isLairCleared(director, lairId)) {
        message = found->name + " is already cleared.";
        return false;
    }
    const auto* profile = data_.enemy("bandit_chief");
    if (profile == nullptr) profile = data_.enemy("road_bandit");
    if (profile == nullptr) {
        message = "The lair has no defender profile.";
        return false;
    }
    auto opponent = makeProfileEnemy(*profile, 1,
        static_cast<unsigned>(systems::LootEngine::seedFor(
            "wild_lair|" + lairId, state_.world.day, 0) & 0xffffffffull));
    opponent.name = found->name + " Chief";
    // The chief and a pair of guards fight as a real group encounter.
    std::vector<systems::EncounterUnitInput> units;
    systems::EncounterUnitInput chief;
    chief.character = opponent;
    chief.boss = true;
    chief.archetype = profile->kind.empty() ? "bandit" : profile->kind;
    units.push_back(std::move(chief));
    const auto* guardProfile = data_.enemy("road_bandit");
    if (guardProfile != nullptr) {
        for (int guard = 0; guard < 2; ++guard) {
            systems::EncounterUnitInput unit;
            unit.character = makeProfileEnemy(*guardProfile, 1,
                static_cast<unsigned>(systems::LootEngine::seedFor(
                    "wild_lair|guard|" + lairId + "|" + std::to_string(guard),
                    state_.world.day, 0) & 0xffffffffull));
            unit.character.name = found->name + " Guard " +
                std::string(1, static_cast<char>('A' + guard));
            unit.archetype = "bandit";
            units.push_back(std::move(unit));
        }
    }
    queuePendingBattle(std::move(opponent), "wild_lair", profile->id, lairId);
    pendingBattle_.placeId = area.id;
    pendingBattle_.lairId = lairId;
    pendingBattle_.enemyProfileId = profile->id;
    const std::string lairWeather = [&] {
        const auto pulse = state_.townPulse.find(state_.currentTownId);
        return pulse != state_.townPulse.end() && !pulse->second.weatherKind.empty()
            ? pulse->second.weatherKind : std::string{"clear"};
    }();
    configurePendingGroup(std::move(units), "phalanx", "bandit", "wilds", lairWeather);
    message = "You assault " + found->name + "; its chief and guards block your path (" +
        std::to_string(pendingBattle_.groupEnemies.size()) + " defenders).";
    return true;
}

std::string GameSession::clearWildernessLair(const std::string& lairId) {
    const auto& area = currentWildernessArea();
    if (area.id.empty()) return "There is no wilderness lair here.";
    const auto found = std::find_if(area.lairs.begin(), area.lairs.end(),
        [&lairId](const auto& lair) { return lair.id == lairId; });
    if (found == area.lairs.end()) return "No such lair exists here.";
    auto& director = state_.wildernessDirectors[area.id];
    if (systems::WildernessDirector::isLairCleared(director, lairId))
        return found->name + " is already cleared.";
    systems::WildernessDirector::recordLairCleared(director, lairId);
    const std::string townId = area.townId.empty() ? state_.currentTownId : area.townId;
    auto& pulse = state_.townPulse[townId];
    pulse.pendingBanditBounties += 1;
    pulse.activeEventKind = "shortage";
    pulse.activeEventMessage = "A bandit lair near " + area.name + " was cleared.";
    const std::string message = found->name + " is cleared. The bounty board at " +
        townId + " is notified.";
    recordEvent(core::DomainEventType::World, message);
    recordChronicle("danger", message, 2);
    return message;
}

std::vector<const core::Npc*> GameSession::localAreaVisitors() const {
    std::vector<const core::Npc*> visitors;
    if (!state_.inLocalArea && state_.currentLocationId.empty()) return visitors;
    const std::string marker = state_.inLocalArea
        ? systems::WorldRegionEngine::localAreaId(state_.localAreaTownId.empty()
            ? state_.currentTownId : state_.localAreaTownId,
            state_.localAreaX, state_.localAreaY) +
            (state_.localAreaLayer == "surface" ? std::string{}
                : ":" + state_.localAreaLayer)
        : state_.currentLocationId;
    for (const auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.currentLocationId != marker) continue;
        visitors.push_back(&npc);
    }
    return visitors;
}

std::vector<const core::Npc*> GameSession::locationVisitors(
        const std::string& locationId) const {
    std::vector<const core::Npc*> visitors;
    if (locationId.empty()) return visitors;
    for (const auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.currentLocationId != locationId) continue;
        visitors.push_back(&npc);
    }
    return visitors;
}

void GameSession::setLocalPlayerCell(int x, int y) {
    const auto& area = localArea();
    if (!area.walkable(x, y)) return;
    state_.localPlayerX = x;
    state_.localPlayerY = y;
}

std::vector<systems::NpcSlot> GameSession::townNpcSlots(
        const registry::TownDefinition& town, int hour) const {
    const auto roster = backgroundNpcs(town.id);
    std::string key = town.id + "|" + std::to_string(hour) + "|" +
        std::to_string(roster.size());
    for (const auto& bg : roster) key += "|" + bg.id;
    for (const auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.settlementId != town.id) continue;
        key += "|" + npc.persistentId + ":" + npc.currentLocationId + ":" +
            npc.homeId;
    }
    if (townSlotCacheKey_ == key) return townSlotCache_;
    systems::LayoutGrid grid(town.mapWidth, town.mapHeight);
    for (const auto& cell : town.mapCells) {
        std::uint16_t mask = systems::layoutFlag(systems::LayoutFlag::Road);
        if (cell.kind == "building")
            mask = systems::layoutFlag(systems::LayoutFlag::Building);
        else if (cell.kind == "water")
            mask = systems::layoutFlag(systems::LayoutFlag::Water);
        else if (cell.kind == "plaza")
            mask = systems::layoutFlag(systems::LayoutFlag::Plaza);
        else if (cell.kind == "gate")
            mask = systems::layoutFlag(systems::LayoutFlag::Gate) |
                systems::layoutFlag(systems::LayoutFlag::Road);
        else if (cell.kind == "garden")
            mask = systems::layoutFlag(systems::LayoutFlag::Garden);
        else if (cell.kind == "dirt")
            mask = systems::layoutFlag(systems::LayoutFlag::Dirt);
        grid.addFlags(cell.gridX, cell.gridY, mask);
    }
    const auto anchors = systems::TownLayoutEngine::buildNpcAnchors(town);
    std::unordered_map<std::string, const core::Npc*> npcById;
    std::unordered_map<std::string, const systems::BackgroundNpc*> bgById;
    std::vector<std::string> ids;
    for (const auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.settlementId != town.id) continue;
        ids.push_back(npc.persistentId);
        npcById.emplace(npc.persistentId, &npc);
    }
    for (const auto& bg : roster) {
        ids.push_back(bg.id);
        bgById.emplace(bg.id, &bg);
    }
    const auto& space = systems::TownMapEngine::space(state_, town.id);
    const systems::GridPoint player{space.playerGridX, space.playerGridY};
    townSlotCache_ = systems::bindNpcSlots(
        grid, anchors, ids, town.id, player,
        [&town, &anchors, &npcById, &bgById, hour](const std::string& id) {
            if (id.rfind("bg:", 0) == 0) {
                const auto found = bgById.find(id);
                return found == bgById.end()
                    ? std::string{}
                    : systems::PopulaceEngine::preferredAnchorId(
                          *found->second, hour, town, anchors);
            }
            const auto found = npcById.find(id);
            if (found == npcById.end()) return std::string{};
            if (systems::TownMapEngine::building(town,
                    found->second->currentLocationId) != nullptr)
                return "door:" + found->second->currentLocationId;
            if (systems::TownMapEngine::building(town,
                    found->second->homeId) != nullptr)
                return "door:" + found->second->homeId;
            return std::string{};
        });
    townSlotCacheKey_ = key;
    return townSlotCache_;
}

std::string GameSession::attackActorName(const std::string& actorId) const {
    if (actorId.rfind("bg:", 0) == 0) {
        if (const auto bg = findBackgroundNpc(actorId)) return bg->name;
    } else if (actorId.rfind("beast:", 0) == 0) {
        if (const auto beast = findWildBeast(actorId)) return beast->name;
    } else if (const auto* npc = findNpc(actorId)) {
        return npc->character.name;
    }
    return "them";
}

bool GameSession::currentPlayerMapCell(systems::GridPoint& cell) const {
    if (state_.inLocalArea) {
        const auto& area = localArea();
        cell = {state_.localPlayerX, state_.localPlayerY};
        if (!area.walkable(cell.x, cell.y)) cell = area.entrance;
        return true;
    }
    if (!state_.currentLocationId.empty()) {
        const auto& area = static_cast<const GameSession*>(this)->currentWildernessArea();
        if (area.id.empty()) return false;
        if (state_.wildsPlayerLocationId == state_.currentLocationId &&
            area.walkable(state_.wildsPlayerX, state_.wildsPlayerY)) {
            cell = {state_.wildsPlayerX, state_.wildsPlayerY};
        } else {
            cell = area.entrance;
        }
        return true;
    }
    if (state_.currentTownId.empty()) return false;
    const auto* town = townEngine_.town(state_.currentTownId);
    if (town == nullptr) return false;
    const auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
    cell = {space.playerGridX, space.playerGridY};
    return true;
}

bool GameSession::actorAttackCell(const std::string& actorId,
                                  systems::GridPoint& cell) const {
    if (actorId.rfind("bg:", 0) == 0) {
        const auto bg = findBackgroundNpc(actorId);
        if (!bg.has_value()) return false;
        if (state_.inLocalArea || !state_.currentLocationId.empty() ||
            bg->townId != state_.currentTownId)
            return false;
        const auto* town = townEngine_.town(bg->townId);
        if (town == nullptr) return false;
        const int hour = townEngine_.currentHour(state_);
        for (const auto& slot : townNpcSlots(*town, hour)) {
            if (slot.npcId != actorId) continue;
            cell = slot.cell;
            return true;
        }
        return false;
    }
    if (actorId.rfind("beast:", 0) == 0) {
        const auto beast = findWildBeast(actorId);
        if (!beast.has_value()) return false;
        const bool here = state_.inLocalArea
            ? beast->placeId == localArea().id
            : (!state_.currentLocationId.empty() &&
               beast->placeId == state_.currentLocationId);
        if (!here) return false;
        // Keep the range check aligned with the mover shown on the map when
        // live motion exists; beasts without a mover use their generated cell.
        (void)currentWildernessActors();
        if (wildernessMotion_.contains(actorId))
            cell = wildernessMotion_.nearestCell(actorId);
        else
            cell = beast->cell;
        return true;
    }
    const auto* npc = findNpc(actorId);
    if (npc == nullptr || !npc->alive) return false;
    if (state_.inLocalArea || !state_.currentLocationId.empty() ||
        npc->settlementId != state_.currentTownId)
        return false;
    const auto* town = townEngine_.town(state_.currentTownId);
    if (town == nullptr) return false;
    const int hour = townEngine_.currentHour(state_);
    for (const auto& slot : townNpcSlots(*town, hour)) {
        if (slot.npcId != actorId) continue;
        cell = slot.cell;
        return true;
    }
    return false;
}

bool GameSession::isActorWithinAttackRange(const std::string& actorId) const {
    systems::GridPoint actorCell;
    systems::GridPoint playerCell;
    if (!actorAttackCell(actorId, actorCell) ||
        !currentPlayerMapCell(playerCell))
        return false;
    return std::abs(actorCell.x - playerCell.x) +
        std::abs(actorCell.y - playerCell.y) <= 1;
}

bool GameSession::startAttackApproach(const std::string& actorId,
                                      std::string& message) {
    systems::GridPoint targetCell;
    if (!actorAttackCell(actorId, targetCell)) {
        message = "That actor is not here.";
        return false;
    }
    systems::GridPoint from;
    if (!currentPlayerMapCell(from)) {
        message = "You cannot find a path to them.";
        return false;
    }
    static constexpr int kDx[4] = {1, -1, 0, 0};
    static constexpr int kDy[4] = {0, 0, 1, -1};
    std::vector<systems::GridPoint> bestPath;
    const std::string name = attackActorName(actorId);
    const bool wilderness = state_.inLocalArea || !state_.currentLocationId.empty();
    if (wilderness) {
        const auto& area = static_cast<const GameSession*>(this)->currentWildernessArea();
        if (area.id.empty()) {
            message = "There is no wilderness here.";
            return false;
        }
        if (!area.walkable(from.x, from.y)) from = area.entrance;
        for (int dir = 0; dir < 4; ++dir) {
            const systems::GridPoint to{targetCell.x + kDx[dir],
                                        targetCell.y + kDy[dir]};
            if (!area.walkable(to.x, to.y)) continue;
            std::vector<systems::GridPoint> path;
            if (!systems::WildernessEngine::path(area, from, to, path) ||
                path.size() < 2)
                continue;
            if (bestPath.empty() || path.size() < bestPath.size())
                bestPath = std::move(path);
        }
        if (bestPath.empty()) {
            message = "No path reaches within one square of " + name + ".";
            return false;
        }
        // A town walk cannot coexist with a wilderness approach.
        townWalk_.cancel();
        attackApproach_.active = true;
        attackApproach_.actorId = actorId;
        attackApproach_.contextKey = "wild:" + area.id;
        attackApproach_.path = std::move(bestPath);
        ++attackApproach_.serial;
        message = "Walking toward " + name + " to attack.";
        return true;
    }
    const auto* town = townEngine_.town(state_.currentTownId);
    if (town == nullptr) {
        message = "You are not in a town or wilderness.";
        return false;
    }
    for (int dir = 0; dir < 4; ++dir) {
        const systems::GridPoint to{targetCell.x + kDx[dir],
                                    targetCell.y + kDy[dir]};
        if (!systems::TownMapEngine::walkable(*town, to.x, to.y)) continue;
        std::vector<systems::GridPoint> path;
        if (!systems::TownMapEngine::walkingPath(*town, from.x, from.y,
                to.x, to.y, path) || path.size() < 2)
            continue;
        if (bestPath.empty() || path.size() < bestPath.size())
            bestPath = std::move(path);
    }
    if (bestPath.empty()) {
        message = "No path reaches within one square of " + name + ".";
        return false;
    }
    auto& space = systems::TownMapEngine::space(state_, town->id);
    space.currentBuildingId.clear();
    space.currentRoomId.clear();
    space.trespass = false;
    space.trespassBuildingId.clear();
    space.hidden = false;
    space.awareness = "unaware";
    space.suspicion = 0;
    townWalk_.start(std::move(bestPath));
    attackApproach_.active = true;
    attackApproach_.actorId = actorId;
    attackApproach_.contextKey = "town:" + town->id;
    attackApproach_.path.clear();
    ++attackApproach_.serial;
    message = "Walking toward " + name + " to attack.";
    return true;
}

bool GameSession::hasPendingAttackApproach() const {
    return attackApproach_.active;
}

std::uint64_t GameSession::pendingAttackApproachSerial() const {
    return attackApproach_.serial;
}

bool GameSession::pendingWildernessAttackPath(
        std::vector<systems::GridPoint>& path, std::uint64_t& serial) const {
    if (!attackApproach_.active || attackApproach_.path.empty() ||
        attackApproach_.contextKey.rfind("wild:", 0) != 0)
        return false;
    if (state_.inLocalArea) {
        if (attackApproach_.contextKey != "wild:" + localArea().id) return false;
    } else if (!state_.currentLocationId.empty()) {
        if (attackApproach_.contextKey !=
            "wild:" + static_cast<const GameSession*>(this)->currentWildernessArea().id)
            return false;
    } else {
        return false;
    }
    path = attackApproach_.path;
    serial = attackApproach_.serial;
    return true;
}

std::string GameSession::completePendingWildernessAttackApproach() {
    if (!attackApproach_.active ||
        attackApproach_.contextKey.rfind("wild:", 0) != 0)
        return {};
    const std::string actorId = attackApproach_.actorId;
    cancelPendingAttackApproach();
    core::Command command;
    command.type = core::CommandType::AttackNpc;
    command.targetId = actorId;
    return execute(command).message;
}

void GameSession::cancelPendingAttackApproach() {
    attackApproach_.active = false;
    attackApproach_.actorId.clear();
    attackApproach_.contextKey.clear();
    attackApproach_.path.clear();
}

std::string GameSession::commitLocalWalkCell(int x, int y) {
    if (!state_.inLocalArea) return {};
    const auto& area = localArea();
    if (!area.walkable(x, y)) return "That ground cannot be crossed.";
    state_.localPlayerX = x;
    state_.localPlayerY = y;
    // Unified areas replace per-cell random encounter rolls with actor
    // proximity. Only a nearby hostile actor starts an encounter here.
    if (pendingBattle_.active) return {};
    const auto& wilderness = currentWildernessArea();
    for (const auto& actor : currentWildernessActors()) {
        if (!actor.hostile) continue;
        const int distance = std::abs(actor.x - x) + std::abs(actor.y - y);
        if (distance > 1) continue;
        if (actor.kind == "bandit") {
            std::string message;
            if (beginWildernessBanditEncounter(actor.id, message)) return message;
        } else if (actor.kind == "beast") {
            const auto* profile = data_.enemy(actor.profileId);
            if (profile == nullptr) profile = data_.enemy("wild_beast");
            if (profile != nullptr) {
                auto opponent = makeProfileEnemy(*profile, 0,
                    static_cast<unsigned>(systems::LootEngine::seedFor(
                        "wild_actor|" + actor.id, state_.world.day, 0) & 0xffffffffull));
                opponent.name = actor.name;
                queuePendingBattle(std::move(opponent), "wild_beast", profile->id,
                    actor.id);
                pendingBattle_.actorId = actor.id;
                pendingBattle_.placeId = wilderness.id;
                pendingBattle_.enemyProfileId = profile->id;
                return actor.name + " lunges out of cover!";
            }
        }
    }
    return {};
}

void GameSession::clampWildernessPlayerPosition() {
    if (!hasWildernessArea()) return;
    const auto& area = currentWildernessArea();
    if (area.id.empty()) return;
    const auto nearestWalkable = [&area](int x, int y) {
        systems::GridPoint best = area.entrance;
        int bestDistance = std::numeric_limits<int>::max();
        for (int cy = 0; cy < area.height; ++cy) {
            for (int cx = 0; cx < area.width; ++cx) {
                if (!area.walkable(cx, cy) || !area.reachable(cx, cy)) continue;
                const int distance = std::abs(cx - x) + std::abs(cy - y);
                if (distance < bestDistance) {
                    bestDistance = distance;
                    best = {cx, cy};
                }
            }
        }
        return best;
    };
    if (state_.inLocalArea) {
        if (!area.walkable(state_.localPlayerX, state_.localPlayerY) ||
            !area.reachable(state_.localPlayerX, state_.localPlayerY)) {
            const auto cell = nearestWalkable(state_.localPlayerX,
                                              state_.localPlayerY);
            state_.localPlayerX = cell.x;
            state_.localPlayerY = cell.y;
        }
    } else if (state_.wildsPlayerLocationId == state_.currentLocationId) {
        if (state_.wildsPlayerX < 0 || state_.wildsPlayerY < 0 ||
            !area.walkable(state_.wildsPlayerX, state_.wildsPlayerY) ||
            !area.reachable(state_.wildsPlayerX, state_.wildsPlayerY)) {
            const auto cell = nearestWalkable(
                std::max(0, state_.wildsPlayerX),
                std::max(0, state_.wildsPlayerY));
            state_.wildsPlayerX = cell.x;
            state_.wildsPlayerY = cell.y;
        }
    }
}

void GameSession::clampTownPlayerPosition(const registry::TownDefinition& town) {
    auto& space = systems::TownMapEngine::space(state_, town.id);
    if (!space.currentBuildingId.empty()) return;
    if (systems::TownMapEngine::walkable(town, space.playerGridX,
                                         space.playerGridY))
        return;
    const auto cell = systems::TownMapEngine::nearestWalkableCell(
        town, space.playerGridX, space.playerGridY);
    space.playerGridX = cell.x;
    space.playerGridY = cell.y;
}

std::vector<systems::BackgroundNpc> GameSession::backgroundNpcs(
    const std::string& townId) const {
    const auto* town = townEngine_.town(townId);
    if (town == nullptr) return {};
    auto roster = systems::PopulaceEngine::generateForTown(*town, data_.populace(),
                                                           &data_);
    const auto killed = state_.backgroundNpcDead.find(townId);
    if (killed == state_.backgroundNpcDead.end()) return roster;
    std::vector<systems::BackgroundNpc> alive;
    for (const auto& npc : roster) {
        const auto it = killed->second.find(npc.id);
        if (it != killed->second.end() &&
            state_.world.day - it->second < systems::kBackgroundNpcRespawnDays)
            continue;
        alive.push_back(npc);
    }
    return alive;
}

std::optional<systems::BackgroundNpc> GameSession::findBackgroundNpc(
    const std::string& bgId) const {
    if (bgId.rfind("bg:", 0) != 0) return std::nullopt;
    const std::string rest = bgId.substr(3);
    const std::size_t split = rest.rfind(':');
    if (split == std::string::npos) return std::nullopt;
    const std::string townId = rest.substr(0, split);
    const auto* town = townEngine_.town(townId);
    if (town == nullptr) return std::nullopt;
    for (const auto& npc : systems::PopulaceEngine::generateForTown(
             *town, data_.populace(), &data_))
        if (npc.id == bgId) return npc;
    return std::nullopt;
}

std::vector<systems::WildBeast> GameSession::generateWildBeasts(
        const std::string& placeId) const {
    systems::WildernessArea area;
    bool foundArea = false;
    if (const auto* location = data_.location(placeId); location != nullptr) {
        const auto environment = gatherEnvironmentFor(location->townId);
        const auto spec = systems::WildernessEngine::specForLocation(*location, data_,
            &catalog_, &balance_, &environment);
        area = systems::WildernessEngine::generate(data_, spec);
        foundArea = true;
    } else if (placeId.rfind("wilds:", 0) == 0) {
        const std::string rest = placeId.substr(6);
        const std::size_t split = rest.rfind(':');
        if (split != std::string::npos) {
            const auto* location = data_.location(rest.substr(0, split));
            if (location != nullptr) {
                const auto environment = gatherEnvironmentFor(location->townId);
                const auto spec = systems::WildernessEngine::specForLocation(
                    *location, data_, &catalog_, &balance_, &environment);
                if (spec.id == placeId) {
                    area = systems::WildernessEngine::generate(data_, spec);
                    foundArea = true;
                }
            }
        }
    }
    if (!foundArea) {
        std::string townId;
        int x = 0;
        int y = 0;
        std::string layer;
        if (parseLocalAreaId(placeId, townId, x, y, layer)) {
            std::string biomeId;
            std::string caveBiome;
            std::string peakBiome;
            if (state_.inLocalArea && localArea().id == placeId) {
                const auto& current = localArea();
                biomeId = current.biomeId;
                caveBiome = current.caveBiome;
                peakBiome = current.peakBiome;
            } else {
                if (const auto* worldCell = worldCellAt(x, y)) {
                    biomeId = layer == "surface" ? worldCell->biomeId
                        : layer == "cave" ? worldCell->caveBiome
                                          : worldCell->peakBiome;
                }
            }
            if (biomeId.empty() || data_.biome(biomeId) == nullptr)
                biomeId = layer == "cave" ? "crystal_cavern"
                    : layer == "peak" ? "moonlit_summit" : "river_meadow";
            const auto environment = gatherEnvironmentFor(townId);
            const auto* parentCell = worldCellAt(x, y);
            const std::string localCaveBiome = parentCell != nullptr &&
                    parentCell->caveAccess ? parentCell->caveBiome : std::string{};
            const std::string localPeakBiome = parentCell != nullptr &&
                    parentCell->peakAccess ? parentCell->peakBiome : std::string{};
            const auto spec = systems::WildernessEngine::specForLocal(data_, townId,
                x, y, biomeId, layer, localCaveBiome, localPeakBiome, &catalog_,
                &balance_, &environment);
            if (spec.id == placeId) {
                area = systems::WildernessEngine::generate(data_, spec);
                foundArea = true;
            }
        }
    }
    if (!foundArea || area.id.empty()) return {};
    core::WildernessDirectorState baseline;
    const core::WildernessDirectorState* director = &baseline;
    if (const auto found = state_.wildernessDirectors.find(area.id);
        found != state_.wildernessDirectors.end())
        director = &found->second;
    const auto context = populationContextFor(state_, area, data_);
    const auto actors = systems::WildernessDirector::placeActors(area, data_,
        context, *director);
    std::vector<systems::WildBeast> beasts;
    for (const auto& actor : actors) {
        if (actor.kind != "beast") continue;
        const std::string suffix = actor.id.substr(actor.id.rfind(':') + 1);
        const auto* animal = data_.animal(actor.speciesId);
        const auto* profile = data_.enemy(actor.profileId);
        systems::WildBeast beast;
        beast.actorId = "beast:" + placeId + ":" + suffix;
        beast.placeId = placeId;
        beast.speciesId = actor.speciesId;
        beast.name = actor.name;
        beast.kind = animal != nullptr ? animal->kind
            : (profile != nullptr ? profile->kind : std::string{"beast"});
        beast.sprite = animal != nullptr ? animal->sprite : std::string{};
        beast.profileId = actor.profileId;
        beast.description = animal != nullptr ? animal->description : std::string{};
        beast.tier = animal != nullptr ? animal->tier
            : (profile != nullptr ? profile->tierMin : 0);
        beast.cell = {actor.x, actor.y};
        beast.packId = 0;
        beast.packIndex = static_cast<int>(suffix.empty() ? 0 : std::stoi(suffix));
        beast.aggression = animal != nullptr
            ? static_cast<float>(animal->aggression) : 0.5f;
        beast.fleeChance = animal != nullptr
            ? static_cast<float>(animal->fleeChance) : 0.2f;
        beasts.push_back(std::move(beast));
    }
    return beasts;
}

std::vector<systems::WildBeast> GameSession::wildBeastsAt(
    const std::string& placeId) const {
    auto beasts = generateWildBeasts(placeId);
    const auto killed = state_.wildBeastKills.find(placeId);
    if (killed == state_.wildBeastKills.end()) return beasts;
    std::vector<systems::WildBeast> alive;
    for (const auto& beast : beasts) {
        const auto it = killed->second.find(beast.actorId);
        if (it != killed->second.end() &&
            state_.world.day - it->second < systems::kWildBeastRespawnDays)
            continue;
        alive.push_back(beast);
    }
    return alive;
}

std::optional<systems::WildBeast> GameSession::findWildBeast(
    const std::string& actorId) const {
    if (actorId.rfind("beast:", 0) != 0) return std::nullopt;
    const std::string rest = actorId.substr(6);
    const std::size_t split = rest.rfind(':');
    if (split == std::string::npos) return std::nullopt;
    const std::string placeId = rest.substr(0, split);
    for (const auto& beast : generateWildBeasts(placeId))
        if (beast.actorId == actorId) return beast;
    return std::nullopt;
}

void GameSession::ensureTravelSkills() {
    if (!hasCharacter()) return;
    auto& skills = character().learnedCombatSkills;
    const auto has = [&skills](const char* id) {
        return std::find(skills.begin(), skills.end(), id) != skills.end();
    };
    if (data_.technique("running") != nullptr && !has("running"))
        skills.push_back("running");
    const auto wings = character().anatomy.nodes.find("wings");
    if (data_.technique("flying") != nullptr && wings != character().anatomy.nodes.end() &&
        !wings->second.incapacitated() &&
        wings->second.integrity >= 0.35 * wings->second.maximumIntegrity &&
        !has("flying"))
        skills.push_back("flying");
    if (character().selectedTravelSkillId.empty() && has("running"))
        character().selectedTravelSkillId = "running";
}

bool GameSession::setSelectedTravelSkill(const std::string& skillId,
                                         std::string& message) {
    if (!hasCharacter()) {
        message = "No character.";
        return false;
    }
    ensureTravelSkills();
    if (skillId.empty()) {
        character().selectedTravelSkillId.clear();
        message = "Travel mode: walking pace.";
        return true;
    }
    const auto resolved = techniqueProgression_.resolveTechnique(character(), skillId);
    if (!resolved.has_value()) {
        message = "Unknown travel skill.";
        return false;
    }
    const auto& skills = character().learnedCombatSkills;
    const bool learned = std::find(skills.begin(), skills.end(), skillId) != skills.end();
    if (!learned || (!resolved->travelCapable && resolved->travelSpeedFactor >= 1.0)) {
        message = skillId + " is not a usable travel skill you know.";
        return false;
    }
    if (skillId == "flying") {
        const auto wings = character().anatomy.nodes.find("wings");
        if (wings == character().anatomy.nodes.end() || wings->second.incapacitated() ||
            wings->second.integrity < 0.35 * wings->second.maximumIntegrity) {
            message = "Your wings are too damaged to fly.";
            return false;
        }
    }
    character().selectedTravelSkillId = skillId;
    message = "Travel mode: " + resolved->name + ".";
    return true;
}

std::string GameSession::leaveBuildingInternal() {
    auto& space = systems::TownMapEngine::space(state_, state_.currentTownId);
    if (space.currentBuildingId.empty()) return {};
    const bool confronted =
        space.awareness == "confronted" || space.awareness == "hostile";
    std::string message;
    if (confronted) {
        space.alarmLevel += 1;
        space.alarmUntilDay = std::max(space.alarmUntilDay,
                                       state_.world.day + balance_.townSpace.alarmDecayDays);
        message = "You push back out the door; shouts follow you into the street.";
    } else {
        message = "You step back out into the street.";
    }
    space.currentBuildingId.clear();
    space.currentRoomId.clear();
    space.trespass = false;
    space.trespassBuildingId.clear();
    space.hidden = false;
    space.awareness = "unaware";
    space.suspicion = 0;
    advanceHours(1.0 / 60.0);
    return message;
}

void GameSession::setWildsPlayerCell(int x, int y) {
    if (state_.currentLocationId.empty()) return;
    state_.wildsPlayerX = x;
    state_.wildsPlayerY = y;
    state_.wildsPlayerLocationId = state_.currentLocationId;
}

void GameSession::enterTownRegion(const std::string& townId) {
    state_.worldRegionTownId = townId;
    state_.inLocalArea = false;
    state_.localAreaTownId = townId;
    state_.localAreaLayer = "surface";
    state_.localAreaBiomeId.clear();
    worldRegionCacheKey_.clear();
    localAreaCacheKey_.clear();
    const auto* town = townEngine_.town(townId);
    if (town != nullptr) {
        state_.worldGridX = town->mapGX;
        state_.worldGridY = town->mapGY;
        clampTownPlayerPosition(*town);
    }
}

std::string GameSession::currentBiomeId() const {
    if (state_.inLocalArea) return localArea().biomeId;
    if (const auto* location = currentLocation())
        return systems::WorldRegionEngine::biomeForLocationKind(location->kind);
    if (const auto* cell = currentWorldCell())
        return cell->biomeId;
    return "river_meadow";
}

std::string GameSession::currentBiomeName() const {
    if (const auto* biome = data_.biome(currentBiomeId()))
        return biome->name;
    if (state_.currentLocationId.empty() && state_.worldGridX ==
            worldRegion().townX && state_.worldGridY == worldRegion().townY)
        return "Town";
    return "Wilderness";
}

double GameSession::environmentAttunement(const std::string& attunementId) const {
    const auto found = character().environmentAttunements.find(attunementId);
    return found == character().environmentAttunements.end()
        ? 0.0 : std::clamp(found->second, 0.0, 10.0);
}

double GameSession::currentAmbientDensity() const {
    double density = ambientForTown(state_.currentTownId);
    if (state_.inLocalArea) {
        const auto& area = localArea();
        if (const auto* cell = area.cell(state_.localPlayerX, state_.localPlayerY))
            density = std::max(0.0, cell->qi);
    } else if (const auto* location = currentLocation()) {
        density = std::max(0.0, location->ambientQi);
    } else if (const auto* cell = currentWorldCell()) {
        density = std::max(0.0, cell->qi);
    }
    if (!presentPropertyId_.empty() && atProperty(presentPropertyId_)) {
        const auto owned = state_.ownedProperties.find(presentPropertyId_);
        if (owned != state_.ownedProperties.end() && owned->second.arrayEnabled &&
            owned->second.arrayTier > 0 && owned->second.arrayChargeUnits > 0.0)
            density += 0.05 * owned->second.arrayTier;
    }
    return density;
}

GameSession::EnvironmentConditions GameSession::environmentConditions() const {
    EnvironmentConditions conditions;
    const int hour = static_cast<int>(std::floor(
        std::fmod(state_.hoursIntoDay + 24.0, 24.0)));
    conditions.timeOfDay = hour >= 5 && hour < 7 ? "dawn"
        : hour >= 7 && hour < 18 ? "day"
        : hour >= 18 && hour < 20 ? "dusk" : "night";
    conditions.layer = state_.inLocalArea
        ? state_.localAreaLayer : std::string{"surface"};
    conditions.outdoor = conditions.layer == "surface" ||
        conditions.layer == "peak";
    const auto* biome = data_.biome(currentBiomeId());
    const std::string weather = weatherKindFor(state_.currentTownId);
    const double weatherSun = weather == "clear" ? 1.0
        : weather == "rain" ? 0.35
        : weather == "storm" ? 0.15
        : weather == "snow" ? 0.45 : 1.0;
    const double timeSun = conditions.timeOfDay == "day" ? 1.0
        : conditions.timeOfDay == "dawn" ? 0.60
        : conditions.timeOfDay == "dusk" ? 0.40 : 0.0;
    const double canopy = biome != nullptr && biome->family == "verdant"
        ? 0.80 : 1.0;
    conditions.sunlight = conditions.outdoor
        ? std::clamp(timeSun * weatherSun * canopy, 0.0, 1.0) : 0.0;
    conditions.moonlight = conditions.outdoor &&
        (hour >= 19 || hour < 5) &&
        (weather == "clear" || weather == "cloud");

    const double timeYang = conditions.timeOfDay == "day" ? 1.0
        : conditions.timeOfDay == "dawn" ? 0.75
        : conditions.timeOfDay == "dusk" ? 0.45 : 0.10;
    const double timeYin = conditions.timeOfDay == "night" ? 1.0
        : conditions.timeOfDay == "dusk" ? 0.80
        : conditions.timeOfDay == "dawn" ? 0.45 : 0.10;
    const double biomeYang = biome != nullptr ? biome->yang : 0.5;
    const double biomeYin = biome != nullptr ? biome->yin : 0.5;
    conditions.yang = std::clamp(0.55 * biomeYang + 0.45 * timeYang, 0.0, 1.0);
    conditions.yin = std::clamp(0.55 * biomeYin + 0.45 * timeYin +
        (conditions.moonlight ? 0.08 : 0.0), 0.0, 1.0);
    return conditions;
}

namespace {
// Positive affinity favours a high condition value; negative is drained by it.
double environmentAffinity(double affinity, double condition) {
    return std::clamp(1.0 + affinity * (condition - 0.5), 0.40, 1.60);
}
} // namespace

double GameSession::methodEnvironmentFactor() const {
    const auto activeIt = std::find_if(character().cultivation.methods.begin(),
        character().cultivation.methods.end(),
        [](const core::CultivationMethodState& method) {
            return method.activelyCultivated;
        });
    if (activeIt == character().cultivation.methods.end()) return 1.0;
    const auto* definition = data_.method(activeIt->id);
    if (definition == nullptr) return 1.0;
    const std::string biomeId = currentBiomeId();
    const EnvironmentConditions conditions = environmentConditions();
    const std::string& layer = conditions.layer;
    const std::string& time = conditions.timeOfDay;
    double factor = 1.0;
    if (const auto found = definition->biomeMultipliers.find(biomeId);
        found != definition->biomeMultipliers.end())
        factor *= found->second;
    if (const auto found = definition->layerMultipliers.find(layer);
        found != definition->layerMultipliers.end())
        factor *= found->second;
    if (const auto found = definition->timeMultipliers.find(time);
        found != definition->timeMultipliers.end())
        factor *= found->second;

    // Hazard affinity (plan ?3.3): only active hazards on the current cell
    // participate. No biome-pool fallback: biome theme is already represented
    // by the terrain multiplier.
    if (!definition->hazardPenalties.empty()) {
        static const std::vector<systems::HazardInstance> noHazards;
        const std::vector<systems::HazardInstance>* hazards = &noHazards;
        if (state_.inLocalArea) {
            if (const auto* localCell = localArea().cell(state_.localPlayerX,
                    state_.localPlayerY))
                hazards = &localCell->hazards;
        } else if (const auto* worldCell = currentWorldCell()) {
            hazards = &worldCell->hazards;
        }
        factor *= systems::activeHazardAffinityMultiplier(*definition,
            *hazards);
    }

    if (definition->moonlightRequired) {
        if (!conditions.moonlight) {
            factor *= 0.20;
        } else {
            const int phase = static_cast<int>(((state_.world.day % 8) + 8) % 8);
            factor *= 0.95 + 0.06 * phase;
        }
    }

    factor *= environmentAffinity(definition->sunlightAffinity,
        conditions.sunlight);
    factor *= environmentAffinity(definition->yangAffinity, conditions.yang);
    factor *= environmentAffinity(definition->yinAffinity, conditions.yin);

    const double qi = std::clamp(currentAmbientDensity(), 0.0, 3.0);
    factor *= 0.75 + definition->qiSensitivity * 0.25 * qi;
    const auto* biome = data_.biome(biomeId);
    if (biome != nullptr && !biome->attunement.empty()) {
        factor *= 1.0 + environmentAttunement(biome->attunement) * 0.02;
    }
    return std::clamp(factor, 0.20, 3.0);
}

double GameSession::skillEnvironmentFactor(
        const registry::TechniqueDefinition& technique) const {
    if (!technique.hasEnvironmentProfile) return 1.0;
    const EnvironmentConditions conditions = environmentConditions();
    double factor = 1.0;
    if (const auto found = technique.terrainMultipliers.find(currentBiomeId());
        found != technique.terrainMultipliers.end())
        factor *= found->second;
    if (const auto found = technique.layerMultipliers.find(conditions.layer);
        found != technique.layerMultipliers.end())
        factor *= found->second;
    if (const auto found = technique.timeMultipliers.find(conditions.timeOfDay);
        found != technique.timeMultipliers.end())
        factor *= found->second;
    factor *= environmentAffinity(technique.sunlightAffinity,
        conditions.sunlight);
    factor *= environmentAffinity(technique.yangAffinity, conditions.yang);
    factor *= environmentAffinity(technique.yinAffinity, conditions.yin);
    return std::clamp(factor, 0.25, 2.50);
}

double GameSession::skillEnvironmentFactor(const std::string& techniqueId) const {
    const auto* technique = data_.technique(techniqueId);
    return technique != nullptr ? skillEnvironmentFactor(*technique) : 1.0;
}

double GameSession::currentElementalFactor() const {
    std::unordered_map<std::string, double> weights;
    if (state_.inLocalArea) {
        if (const auto* cell = localArea().cell(state_.localPlayerX,
                state_.localPlayerY))
            weights = cell->elements;
    } else if (const auto* location = currentLocation()) {
        weights = location->elementalLean;
    } else if (const auto* worldCell = currentWorldCell()) {
        weights = worldCell->elements;
    }
    const auto activeIt = std::find_if(character().cultivation.methods.begin(),
        character().cultivation.methods.end(),
        [](const core::CultivationMethodState& method) {
            return method.activelyCultivated;
        });
    if (activeIt == character().cultivation.methods.end())
        return methodEnvironmentFactor();
    const auto* definition = data_.method(activeIt->id);
    if (definition == nullptr) return methodEnvironmentFactor();
    const auto alignment = systems::computeElementAlignment(*definition, data_,
        weights, balance_);
    const double factor = alignment.alignment * methodEnvironmentFactor();
    return std::clamp(factor, 0.20, 4.0);
}

std::string GameSession::environmentSummary() const {
    const EnvironmentConditions conditions = environmentConditions();
    const auto* biome = data_.biome(currentBiomeId());
    std::unordered_map<std::string, double> cellElements;
    const std::vector<systems::HazardInstance>* cellHazards = nullptr;
    const systems::LocalCell* localCell = nullptr;
    const systems::WorldCell* worldCell = nullptr;
    if (state_.inLocalArea) {
        localCell = localArea().cell(state_.localPlayerX, state_.localPlayerY);
        if (localCell != nullptr) {
            cellElements = localCell->elements;
            cellHazards = &localCell->hazards;
        }
    } else if (const auto* location = currentLocation()) {
        cellElements = location->elementalLean;
        worldCell = currentWorldCell();
        if (worldCell != nullptr) cellHazards = &worldCell->hazards;
    } else if ((worldCell = currentWorldCell()) != nullptr) {
        cellElements = worldCell->elements;
        cellHazards = &worldCell->hazards;
    }

    const auto active = std::find_if(character().cultivation.methods.begin(),
        character().cultivation.methods.end(),
        [](const core::CultivationMethodState& entry) {
            return entry.activelyCultivated;
        });
    const auto* method = active == character().cultivation.methods.end()
        ? nullptr : data_.method(active->id);
    const auto percent = [](double value) {
        return std::to_string(static_cast<int>(std::lround(value * 100.0)) / 100.0);
    };
    const auto weightText = [](double value) {
        return std::to_string(static_cast<int>(std::lround(value * 100.0)) / 100.0);
    };

    std::string summary = (biome != nullptr ? biome->name : currentBiomeName()) +
        " | " + conditions.layer + " | " + conditions.timeOfDay +
        " | Qi " + weightText(currentAmbientDensity());
    if (!cellElements.empty()) {
        std::vector<std::pair<std::string, double>> ordered(cellElements.begin(),
            cellElements.end());
        std::sort(ordered.begin(), ordered.end(),
            [](const auto& a, const auto& b) {
                if (a.second != b.second) return a.second > b.second;
                return a.first < b.first;
            });
        std::string elementText;
        for (const auto& [id, weight] : ordered) {
            if (!elementText.empty()) elementText += ", ";
            elementText += id + " " + weightText(weight);
        }
        summary += " | elements " + elementText;
    }
    if (cellHazards != nullptr && !cellHazards->empty()) {
        std::string hazardText;
        for (const auto& hazard : *cellHazards) {
            if (!hazardText.empty()) hazardText += ", ";
            hazardText += hazard.id + " " + weightText(hazard.intensity);
        }
        summary += " | hazards " + hazardText;
    }
    summary += " | Sun " + percent(conditions.sunlight) +
        " Yang " + percent(conditions.yang) +
        " Yin " + percent(conditions.yin);
    if (method != nullptr) {
        const double environment = methodEnvironmentFactor();
        const double alignment = systems::computeElementAlignment(*method,
            data_, cellElements, balance_).alignment;
        summary += " | " + method->name + " x" + percent(currentElementalFactor()) +
            " (terrain x" + percent(environment) +
            ", alignment x" + percent(alignment) + ")";
        if (biome != nullptr && !biome->attunement.empty())
            summary += " | " + biome->attunement + " attunement " +
                std::to_string(static_cast<int>(
                    std::lround(environmentAttunement(biome->attunement))));
    }
    return summary;
}

std::vector<GameSession::TravelMapNode> GameSession::travelMapNodes() const {
    std::vector<TravelMapNode> nodes;
    std::set<std::pair<int, int>> usedCells;
    std::unordered_map<std::string, std::pair<int, int>> nodeCells;
    const auto cellCenter = [](int gx, int gy) {
        return std::pair<double, double>{
            (gx + 0.5) / static_cast<double>(MapGridCols),
            1.0 - (gy + 0.5) / static_cast<double>(MapGridRows)};
    };
    int townIndex = 0;
    for (const auto& town : data_.towns()) {
        int gx = town.mapGX;
        int gy = town.mapGY;
        if (gx < 0 || gy < 0 || gx >= MapGridCols || gy >= MapGridRows ||
            usedCells.contains({gx, gy})) {
            gx = 1 + (townIndex * 4) % std::max(1, MapGridCols - 2);
            gy = 1 + (townIndex * 3) % std::max(1, MapGridRows - 2);
            for (int attempt = 0; attempt < 200 && usedCells.contains({gx, gy}); ++attempt) {
                gx = (gx + 1) % MapGridCols;
                if (gx == 0) gy = (gy + 1) % MapGridRows;
            }
        }
        usedCells.insert({gx, gy});
        nodeCells[town.id] = {gx, gy};
        const auto [x, y] = cellCenter(gx, gy);
        TravelMapNode node;
        node.id = town.id;
        node.label = town.name;
        node.kind = "town";
        node.townId = town.id;
        node.x = x;
        node.y = y;
        node.gridX = gx;
        node.gridY = gy;
        node.current = town.id == state_.currentTownId;
        node.discovered = true;
        const auto pulseIt = state_.townPulse.find(town.id);
        if (pulseIt != state_.townPulse.end()) {
            const auto& pulse = pulseIt->second;
            if (pulse.banditSuppressedUntilDay > 0 &&
                state_.world.day <= pulse.banditSuppressedUntilDay)
                node.tint = 1;
            else if (pulse.activeEventKind == "bandits" &&
                     state_.world.day <= pulse.eventExpiresDay)
                node.tint = 2;
            else if (pulse.activeEventKind == "beast" &&
                     state_.world.day <= pulse.eventExpiresDay)
                node.tint = 3;
        }
        nodes.push_back(std::move(node));
        ++townIndex;
    }
    for (const auto& location : data_.locations()) {
        const auto townIt = nodeCells.find(location.townId);
        if (townIt == nodeCells.end()) continue;
        const auto [townGx, townGy] = townIt->second;
        int gx = townGx;
        int gy = townGy;
        // Waystations sit along the road line toward their destination town.
        int centerGx = townGx;
        int centerGy = townGy;
        if (location.kind == "waystation" && !location.routeToTownId.empty()) {
            if (const auto destIt = nodeCells.find(location.routeToTownId);
                destIt != nodeCells.end()) {
                const auto* fromTown = townEngine_.town(location.townId);
                double fraction = 0.5;
                if (fromTown != nullptr) {
                    const auto hoursIt = fromTown->travelHours.find(location.routeToTownId);
                    const int cumulative = location.travelMinutes > 0
                        ? location.travelMinutes
                        : std::max(0, location.travelHours) * 60;
                    if (hoursIt != fromTown->travelHours.end() && hoursIt->second > 0)
                        fraction = std::clamp(
                            static_cast<double>(cumulative) / (hoursIt->second * 60.0),
                            0.0, 1.0);
                }
                centerGx = static_cast<int>(std::lround(
                    townGx + (destIt->second.first - townGx) * fraction));
                centerGy = static_cast<int>(std::lround(
                    townGy + (destIt->second.second - townGy) * fraction));
            }
        }
        bool placed = false;
        for (int radius = 0; radius <= 8 && !placed; ++radius) {
            std::vector<std::pair<int, int>> offsets;
            for (int dy = -radius; dy <= radius; ++dy)
                for (int dx = -radius; dx <= radius; ++dx)
                    if (std::max(std::abs(dx), std::abs(dy)) == radius)
                        offsets.emplace_back(dx, dy);
            std::sort(offsets.begin(), offsets.end(),
                [](const std::pair<int, int>& a, const std::pair<int, int>& b) {
                    return std::atan2(static_cast<double>(a.second),
                               static_cast<double>(a.first)) <
                        std::atan2(static_cast<double>(b.second),
                                   static_cast<double>(b.first));
                });
            for (const auto& [dx, dy] : offsets) {
                const int cx = centerGx + dx;
                const int cy = centerGy + dy;
                if (cx < 0 || cy < 0 || cx >= MapGridCols || cy >= MapGridRows) continue;
                if (usedCells.contains({cx, cy})) continue;
                gx = cx;
                gy = cy;
                placed = true;
                break;
            }
        }
        if (!placed) {
            // Last resort: first free cell on the whole grid.
            for (int cy2 = 0; cy2 < MapGridRows && !placed; ++cy2)
                for (int cx2 = 0; cx2 < MapGridCols && !placed; ++cx2)
                    if (!usedCells.contains({cx2, cy2})) { gx = cx2; gy = cy2; placed = true; }
        }
        usedCells.insert({gx, gy});
        nodeCells[location.id] = {gx, gy};
        const auto [x, y] = cellCenter(gx, gy);
        TravelMapNode node;
        node.id = location.id;
        node.kind = location.kind == "waystation" ? "waystation" : "location";
        node.townId = location.townId;
        node.x = x;
        node.y = y;
        node.gridX = gx;
        node.gridY = gy;
        node.current = location.id == state_.currentLocationId;
        node.visible = location.kind == "waystation" ||
            location.townId == state_.currentTownId || node.current ||
            location.id == state_.transit.toId;
        if (location.kind == "waystation" && !state_.roadSegmentToTown.empty() &&
            ((location.townId == state_.roadSegmentFromTown &&
              location.routeToTownId == state_.roadSegmentToTown) ||
             (location.townId == state_.roadSegmentToTown &&
              location.routeToTownId == state_.roadSegmentFromTown)))
            node.tint = 4; // on the active journey road
        node.discovered = node.current ||
            std::find(state_.visitedLocationIds.begin(), state_.visitedLocationIds.end(),
                location.id) != state_.visitedLocationIds.end();
        node.label = node.discovered ? location.name : "Unknown";
        nodes.push_back(std::move(node));
    }
    for (const auto& site : state_.discoveredSites) {
        const auto parentIt = nodeCells.find(site.parentId);
        if (parentIt == nodeCells.end()) continue;
        int gx = parentIt->second.first;
        int gy = parentIt->second.second;
        for (const auto& [dx, dy] : std::vector<std::pair<int, int>>{
                 {1, -1}, {1, 0}, {0, -1}, {-1, -1}, {2, -1}, {-1, 0}, {0, 1}, {1, 1}}) {
            const int cx = gx + dx;
            const int cy = gy + dy;
            if (cx < 0 || cy < 0 || cx >= MapGridCols || cy >= MapGridRows) continue;
            if (usedCells.contains({cx, cy})) continue;
            gx = cx;
            gy = cy;
            break;
        }
        if (usedCells.contains({gx, gy})) {
            for (int cy2 = 0; cy2 < MapGridRows; ++cy2) {
                bool foundFree = false;
                for (int cx2 = 0; cx2 < MapGridCols; ++cx2) {
                    if (!usedCells.contains({cx2, cy2})) {
                        gx = cx2; gy = cy2; foundFree = true; break;
                    }
                }
                if (foundFree) break;
            }
        }
        usedCells.insert({gx, gy});
        const auto [x, y] = cellCenter(gx, gy);
        TravelMapNode node;
        node.id = site.instanceId;
        const auto* tmpl = data_.hiddenSite(site.templateId);
        node.label = tmpl != nullptr ? tmpl->name : site.templateId;
        node.kind = "site";
        node.townId = site.townId;
        node.x = x;
        node.y = y;
        node.gridX = gx;
        node.gridY = gy;
        node.current = site.instanceId == state_.activeSiteId;
        node.discovered = true;
        nodes.push_back(std::move(node));
    }
    return nodes;
}


void GameSession::advanceFires() {
    const double now = systems::FireSystem::worldMinutes(state_.world.day,
                                                         state_.hoursIntoDay);
    for (auto& fire : state_.fires)
        systems::FireSystem::resolveDue(fire, now, items_.items());
}

bool GameSession::makeCamp(std::string& message) {
    if (sparringBoutActive_) {
        message = "You cannot make camp while a bout is in progress.";
        return false;
    }
    if (!hasWildernessArea()) {
        message = "You can only make camp in the wilderness.";
        return false;
    }
    if (pendingBattle_.active) {
        message = "Resolve the current encounter first.";
        return false;
    }
    if (state_.activity.active) {
        message = "Finish the current activity before making camp.";
        return false;
    }
    if (character().inventory.stackFor("tinderbox") == nullptr) {
        message = "You need a tinderbox to light a campfire.";
        return false;
    }
    auto& area = currentWildernessArea();
    if (area.id.empty()) {
        message = "There is no wilderness here to camp in.";
        return false;
    }
    int px = area.entrance.x;
    int py = area.entrance.y;
    if (state_.inLocalArea) {
        px = state_.localPlayerX;
        py = state_.localPlayerY;
    } else if (state_.wildsPlayerX >= 0 && state_.wildsPlayerY >= 0 &&
               state_.wildsPlayerLocationId == state_.currentLocationId) {
        px = state_.wildsPlayerX;
        py = state_.wildsPlayerY;
    }
    const std::string fireId = systems::FireSystem::fireIdForCamp(area.id, px, py);
    const auto existing = std::find_if(state_.fires.begin(), state_.fires.end(),
        [&fireId](const auto& fire) { return fire.id == fireId; });
    if (existing != state_.fires.end()) {
        existing->lit = true;
        message = "The campfire is already lit here.";
        return true;
    }
    core::FireState fire;
    fire.id = fireId;
    fire.areaKey = area.id;
    fire.kind = "camp";
    fire.x = px;
    fire.y = py;
    fire.lit = true;
    state_.fires.push_back(std::move(fire));
    message = "You make camp and light a fire.";
    recordEvent(core::DomainEventType::World, message);
    return true;
}

std::string GameSession::nearbyFireId() const {
    if (hasWildernessArea()) {
        const auto& area = static_cast<const GameSession*>(this)->currentWildernessArea();
        if (area.id.empty()) return {};
        int px = 0;
        int py = 0;
        if (state_.inLocalArea) {
            px = state_.localPlayerX;
            py = state_.localPlayerY;
        } else if (state_.wildsPlayerX >= 0 && state_.wildsPlayerY >= 0 &&
                   state_.wildsPlayerLocationId == state_.currentLocationId) {
            px = state_.wildsPlayerX;
            py = state_.wildsPlayerY;
        } else {
            px = area.entrance.x;
            py = area.entrance.y;
        }
        for (const auto& fire : state_.fires) {
            if (fire.kind != "camp" || fire.areaKey != area.id) continue;
            if (std::abs(fire.x - px) + std::abs(fire.y - py) <= 1)
                return fire.id;
        }
        return {};
    }
    if (!state_.currentLocationId.empty()) return {};
    const auto* building = currentBuilding();
    if (building == nullptr) return {};
    static const std::unordered_set<std::string> fireBuildings{
        "tavern", "clinic", "alchemist", "spirit_forge", "weaponsmith", "armorer"};
    if (!fireBuildings.contains(building->serviceType)) return {};
    return systems::FireSystem::fireIdForHearth(state_.currentTownId, building->id);
}

std::string GameSession::nearbyFireName() const {
    const std::string fireId = nearbyFireId();
    if (fireId.rfind("camp:", 0) == 0) return "Campfire";
    if (const auto* building = currentBuilding()) return building->name + " hearth";
    return "Fire";
}

const core::FireState* GameSession::fireState(const std::string& fireId) const {
    if (fireId.empty()) return nullptr;
    const auto found = std::find_if(state_.fires.begin(), state_.fires.end(),
        [&fireId](const auto& fire) { return fire.id == fireId; });
    return found == state_.fires.end() ? nullptr : &*found;
}

bool GameSession::addItemToFire(const std::string& fireId, const std::string& itemId,
                                int quantity, int durationMinutes,
                                std::string& message) {
    if (sparringBoutActive_) {
        message = "You cannot tend a fire while a bout is in progress.";
        return false;
    }
    const std::string nearId = nearbyFireId();
    if (nearId.empty()) {
        message = "There is no fire within reach.";
        return false;
    }
    if (fireId.empty() || fireId != nearId) {
        message = "Walk closer to the fire first.";
        return false;
    }
    const auto item = items_.items().find(itemId);
    if (item == items_.items().end()) {
        message = "That item cannot be put in the fire.";
        return false;
    }
    if (itemId == core::GoldCoinItemId) {
        message = "Coins are money, not fire fuel.";
        return false;
    }
    const int owned = [&] {
        int count = 0;
        for (const auto& stack : character().inventory.stacks)
            if (stack.itemId == itemId) count += stack.quantity;
        return count;
    }();
    if (quantity <= 0 || quantity > owned) {
        message = "You do not have that many " + item->second.name + ".";
        return false;
    }
    if (durationMinutes <= 0 || durationMinutes > 1440) {
        message = "Choose a leave time between 1 minute and 24 hours.";
        return false;
    }
    auto fireIt = std::find_if(state_.fires.begin(), state_.fires.end(),
        [&fireId](const auto& fire) { return fire.id == fireId; });
    if (fireIt == state_.fires.end()) {
        if (fireId.rfind("hearth:", 0) != 0) {
            message = "That fire is not lit.";
            return false;
        }
        core::FireState created;
        created.id = fireId;
        created.kind = "hearth";
        created.areaKey = "town:" + state_.currentTownId + ":" +
            (currentBuilding() ? currentBuilding()->id : std::string{});
        created.lit = true;
        state_.fires.push_back(std::move(created));
        fireIt = std::prev(state_.fires.end());
    }
    if (!character().inventory.remove(itemId, quantity, item->second.weight)) {
        message = "Could not take that item from your pack.";
        return false;
    }
    const double now = systems::FireSystem::worldMinutes(state_.world.day,
                                                         state_.hoursIntoDay);
    core::FireBatchState batch;
    batch.itemId = itemId;
    batch.quantity = quantity;
    batch.placedAtMinutes = now;
    batch.durationMinutes = static_cast<double>(durationMinutes);
    const std::string baseId = "batch:" + itemId + ":" +
        std::to_string(static_cast<long long>(now * 10.0)) + ":";
    int suffix = static_cast<int>(fireIt->batches.size());
    do {
        batch.id = baseId + std::to_string(suffix++);
    } while (std::any_of(fireIt->batches.begin(), fireIt->batches.end(),
        [&batch](const auto& existing) { return existing.id == batch.id; }));
    fireIt->batches.push_back(std::move(batch));
    message = "Put " + std::to_string(quantity) + "x " + item->second.name +
        " in the fire for " + std::to_string(durationMinutes) + " min.";
    return true;
}

bool GameSession::resolveFireBatchEarly(const std::string& fireId,
                                        const std::string& batchId,
                                        std::string& message) {
    const std::string nearId = nearbyFireId();
    if (nearId.empty() || fireId != nearId) {
        message = "Walk next to the fire first.";
        return false;
    }
    auto fireIt = std::find_if(state_.fires.begin(), state_.fires.end(),
        [&fireId](const auto& fire) { return fire.id == fireId; });
    if (fireIt == state_.fires.end()) {
        message = "That fire is not lit.";
        return false;
    }
    const double now = systems::FireSystem::worldMinutes(state_.world.day,
                                                         state_.hoursIntoDay);
    const auto batchBefore = std::find_if(fireIt->batches.begin(), fireIt->batches.end(),
        [&batchId](const auto& batch) { return batch.id == batchId; });
    if (batchBefore == fireIt->batches.end()) {
        message = "That batch is no longer in the fire.";
        return false;
    }
    if (batchBefore->resolved) {
        message = "That batch is already finished; collect it instead.";
        return false;
    }
    if (!systems::FireSystem::resolveEarly(*fireIt, batchId, now, items_.items())) {
        message = "That batch could not be taken out.";
        return false;
    }
    const auto batch = std::find_if(fireIt->batches.begin(), fireIt->batches.end(),
        [&batchId](const auto& entry) { return entry.id == batchId; });
    const auto result = items_.items().find(batch->resultItemId);
    const std::string resultName = result == items_.items().end()
        ? batch->resultItemId : result->second.name;
    if (batch->resultItemId == batch->itemId) {
        message = "Took the batch out early: still " + resultName + ".";
    } else if (batch->resultItemId.find("scraps") != std::string::npos) {
        message = "Took the batch out too late: it crumbled into " +
            std::to_string(batch->resultQuantity) + "x " + resultName + ".";
    } else {
        message = "Took the batch out: " + std::to_string(batch->resultQuantity) +
            "x " + resultName + ".";
    }
    return true;
}

bool GameSession::collectFireBatch(const std::string& fireId,
                                   const std::string& batchId, std::string& message) {
    const std::string nearId = nearbyFireId();
    if (nearId.empty() || fireId != nearId) {
        message = "Walk next to the fire first.";
        return false;
    }
    auto fireIt = std::find_if(state_.fires.begin(), state_.fires.end(),
        [&fireId](const auto& fire) { return fire.id == fireId; });
    if (fireIt == state_.fires.end()) {
        message = "That fire is not lit.";
        return false;
    }
    const auto batchIt = std::find_if(fireIt->batches.begin(), fireIt->batches.end(),
        [&batchId](const auto& batch) { return batch.id == batchId; });
    if (batchIt == fireIt->batches.end()) {
        message = "That batch is no longer in the fire.";
        return false;
    }
    if (!batchIt->resolved) {
        message = "That batch is still in the fire.";
        return false;
    }
    const auto item = items_.items().find(batchIt->resultItemId);
    if (item == items_.items().end()) {
        message = "The fire left something unrecognizable.";
        return false;
    }
    if (!character().inventory.add(item->second, batchIt->resultQuantity)) {
        message = "Your pack is too full to collect the result.";
        return false;
    }
    message = "Collected " + std::to_string(batchIt->resultQuantity) + "x " +
        item->second.name + " from the fire.";
    fireIt->batches.erase(batchIt);
    recordEvent(core::DomainEventType::Item, message);
    return true;
}

} // namespace terra::app
