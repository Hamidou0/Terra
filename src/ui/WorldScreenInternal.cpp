#include "WorldScreenInternal.h"

#include <algorithm>

namespace terra::ui {

const registry::TownBuildingDefinition* findTownBuilding(const registry::TownDefinition& town,
                                                         const std::string& id) {
    const auto found = std::find_if(town.buildings.begin(), town.buildings.end(),
        [&id](const auto& building) { return building.id == id; });
    return found == town.buildings.end() ? nullptr : &*found;
}

const registry::BuildingDefinition* findBuildingDefinition(
        const registry::GameDataRegistry& data, const std::string& id) {
    const auto found = std::find_if(data.buildings().begin(), data.buildings().end(),
        [&id](const auto& building) { return building.id == id; });
    return found == data.buildings().end() ? nullptr : &*found;
}

const core::Npc* findNpc(const core::GameState& state, const std::string& id) {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(state.world.npcs.begin(), state.world.npcs.end(),
        [&id](const auto& npc) { return npc.persistentId == id; });
    return found == state.world.npcs.end() ? nullptr : &*found;
}

const registry::ActivityDefinition* findActivity(const registry::GameDataRegistry& data,
                                                  const std::string& id) {
    const auto found = std::find_if(data.activities().begin(), data.activities().end(),
        [&id](const auto& activity) { return activity.id == id; });
    return found == data.activities().end() ? nullptr : &*found;
}

const char* topicLabel(const std::string& id) {
    if (id == "greeting") return "Greet";
    if (id == "rumors") return "Rumors";
    if (id == "news") return "Town news";
    if (id == "directions") return "Directions";
    if (id == "person") return "About them";
    if (id == "ties") return "Their ties";
    if (id == "about_you") return "About you";
    if (id == "upto") return "What are you doing?";
    if (id == "work") return "Work";
    if (id == "family") return "Family";
    if (id == "token") return "Teleport token";
    if (id == "advice") return "Advice";
    if (id == "factions") return "Factions";
    return id.c_str();
}

} // namespace terra::ui
