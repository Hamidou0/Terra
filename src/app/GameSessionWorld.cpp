#include "app/GameSession.h"
#include "app/GameSessionInternal.h"

#include "systems/BodySpeed.h"
#include "systems/InformationEngine.h"
#include "systems/LootEngine.h"
#include "systems/NpcSimulationEngine.h"
#include "systems/NpcSocialEngine.h"
#include "systems/OrganizationSystem.h"
#include "systems/SocietyEngine.h"
#include "systems/WildsMapEngine.h"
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
#include <random>
#include <set>
#include <utility>

namespace terra::app {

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
    localAreaCache_ = systems::LocalAreaEngine::generate(data_, townId, x, y,
        biomeId, layer, seed, caveBiome, peakBiome);
    localAreaCacheKey_ = key;
    return localAreaCache_;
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

std::string GameSession::commitLocalWalkCell(int x, int y) {
    if (!state_.inLocalArea) return {};
    const auto& area = localArea();
    if (!area.walkable(x, y)) return "That ground cannot be crossed.";
    state_.localPlayerX = x;
    state_.localPlayerY = y;
    const double chance = area.layer == "cave" ? 0.012 : 0.008;
    if (!pendingBattle_.active &&
        std::bernoulli_distribution(chance)(rng_))
        return resolveTravelEncounter(state_.currentTownId, 0.5);
    return {};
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
    const auto eligibleFor = [this](const std::vector<std::string>& habitats,
                                    double ambientQi) {
        std::vector<const registry::AnimalDefinition*> eligible;
        for (const auto& animal : data_.animals()) {
            if (animal.sprite.empty()) continue;
            if (data_.enemy(animal.profileId) == nullptr) continue;
            if (ambientQi < animal.minAmbient) continue;
            bool habitat = false;
            for (const auto& kind : habitats)
                if (std::find(animal.habitats.begin(), animal.habitats.end(), kind) !=
                    animal.habitats.end())
                    habitat = true;
            if (habitat) eligible.push_back(&animal);
        }
        return eligible;
    };

    if (const auto* location = data_.location(placeId); location != nullptr) {
        const auto map = systems::WildsMapEngine::generate(*location, data_);
        systems::LayoutGrid grid(map.width, map.height);
        for (int y = 0; y < map.height; ++y)
            for (int x = 0; x < map.width; ++x) {
                const auto* cell = map.cell(x, y);
                if (cell == nullptr || !cell->walkable)
                    grid.addFlags(x, y, systems::layoutFlag(systems::LayoutFlag::Structure));
            }
        for (const auto& prop : map.props)
            grid.addFlags(prop.x, prop.y, systems::layoutFlag(systems::LayoutFlag::Prop));
        core::SeededRng rng(systems::stableSeed(placeId + "|wildlife|v1"));
        return systems::WildlifeEngine::generate(
            grid, map.entrance, placeId,
            eligibleFor({location->kind}, location->ambientQi), rng);
    }

    const auto& area = localArea();
    if (area.id != placeId || area.layer == "cave") return {};
    const auto* biome = data_.biome(area.biomeId);
    if (biome == nullptr) return {};
    std::vector<std::string> habitats;
    if (biome->family == "verdant")
        habitats = {"forest", "fields"};
    else if (biome->family == "earth")
        habitats = {"cliffside", "fields"};
    else if (biome->family == "sky")
        habitats = {"peak", "forest"};
    else if (biome->family == "arcane")
        habitats = {"spirit_spring", "forest"};
    else
        return {};
    systems::LayoutGrid grid(area.width, area.height);
    for (int y = 0; y < area.height; ++y)
        for (int x = 0; x < area.width; ++x) {
            const auto* cell = area.cell(x, y);
            if (cell == nullptr || !cell->walkable)
                grid.addFlags(x, y, systems::layoutFlag(systems::LayoutFlag::Structure));
        }
    for (const auto& prop : area.props)
        grid.addFlags(prop.x, prop.y, systems::layoutFlag(systems::LayoutFlag::Prop));
    core::SeededRng rng(systems::stableSeed(placeId + "|wildlife|v1"));
    return systems::WildlifeEngine::generate(
        grid, area.entrance, placeId, eligibleFor(habitats, biome->qiMaximum), rng);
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
        !wings->second.dismembered &&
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
        if (wings == character().anatomy.nodes.end() || wings->second.dismembered ||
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
    if (state_.inLocalArea) {
        const auto& area = localArea();
        if (const auto* cell = area.cell(state_.localPlayerX, state_.localPlayerY))
            return std::max(0.0, cell->qi);
    }
    if (const auto* location = currentLocation())
        return std::max(0.0, location->ambientQi);
    if (const auto* cell = currentWorldCell())
        return std::max(0.0, cell->qi);
    return ambientForTown(state_.currentTownId);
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

    if (!definition->hazardPenalties.empty()) {
        std::string hazard;
        if (const auto* worldCell = currentWorldCell())
            hazard = worldCell->hazard;
        if (const auto* biome = data_.biome(biomeId);
            hazard.empty() && biome != nullptr && !biome->hazards.empty())
            hazard = biome->hazards.front();
        if (const auto found = definition->hazardPenalties.find(hazard);
            !hazard.empty() && found != definition->hazardPenalties.end())
            factor *= found->second;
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
        const auto& area = localArea();
        if (const auto* cell = area.cell(state_.localPlayerX, state_.localPlayerY);
            cell != nullptr && !cell->element.empty())
            weights[cell->element] = cell->elementWeight;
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
    double matching = 0.0;
    const auto addLean = [&weights, &matching](const std::string& elementId) {
        const auto found = weights.find(elementId);
        if (found != weights.end()) matching += found->second;
    };
    for (const auto& elementId : definition->requirements.elements) addLean(elementId);
    for (const auto& elementId : definition->preferredElements) addLean(elementId);
    for (const auto& tag : definition->tags) addLean(tag);
    double factor = 1.0 + balance_.cultivation.ambientElementalBonusPerLean *
        matching * definition->elementSensitivity;
    factor *= methodEnvironmentFactor();
    return std::clamp(factor, 0.20, 4.0);
}

std::string GameSession::environmentSummary() const {
    const EnvironmentConditions conditions = environmentConditions();
    const auto* biome = data_.biome(currentBiomeId());
    std::string element;
    if (state_.inLocalArea) {
        if (const auto* cell = localArea().cell(state_.localPlayerX,
                state_.localPlayerY);
            cell != nullptr && !cell->element.empty())
            element = cell->element + " " +
                std::to_string(static_cast<int>(std::lround(cell->elementWeight * 10.0)) / 10.0);
    } else if (const auto* worldCell = currentWorldCell();
               worldCell != nullptr && !worldCell->elements.empty()) {
        double best = 0.0;
        for (const auto& [id, weight] : worldCell->elements)
            if (weight > best) {
                best = weight;
                element = id;
            }
    }
    const auto* method = [this]() -> const registry::MethodDefinition* {
        const auto active = std::find_if(character().cultivation.methods.begin(),
            character().cultivation.methods.end(),
            [](const core::CultivationMethodState& entry) {
                return entry.activelyCultivated;
            });
        return active == character().cultivation.methods.end()
            ? nullptr : data_.method(active->id);
    }();
    const auto percent = [](double value) {
        return std::to_string(static_cast<int>(std::lround(value * 100.0)) / 100.0);
    };
    std::string summary = (biome != nullptr ? biome->name : currentBiomeName()) +
        " | " + conditions.layer + " | " + conditions.timeOfDay +
        " | Qi " + percent(currentAmbientDensity());
    if (!element.empty()) summary += " | " + element;
    summary += " | Sun " + percent(conditions.sunlight) +
        " Yang " + percent(conditions.yang) +
        " Yin " + percent(conditions.yin);
    if (method != nullptr) {
        summary += " | " + method->name + " x" +
            percent(methodEnvironmentFactor());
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


} // namespace terra::app
