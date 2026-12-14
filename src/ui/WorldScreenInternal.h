#pragma once

#include "core/GameState.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::ui {

const registry::TownBuildingDefinition* findTownBuilding(
    const registry::TownDefinition& town, const std::string& id);
const registry::BuildingDefinition* findBuildingDefinition(
    const registry::GameDataRegistry& data, const std::string& id);
const core::Npc* findNpc(const core::GameState& state,
                         const std::string& id);
const registry::ActivityDefinition* findActivity(
    const registry::GameDataRegistry& data, const std::string& id);
const char* topicLabel(const std::string& id);

} // namespace terra::ui
