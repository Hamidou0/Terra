#pragma once

#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "core/Npc.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

class NeedsEngine;
class UtilitySkillEngine;

struct DoorResult {
    bool opened{false};
    int minutes{0};
    // Loud methods alert occupants and can trigger a door alarm.
    bool noisy{false};
    std::string message;
};

// Physical-town doors, access rules, and concealment math. All state lives in
// GameState::townSpace so it survives save/load.
class InfiltrationEngine {
public:
    InfiltrationEngine(const registry::GameDataRegistry& data,
                       const config::BalanceConfig& balance);

    static std::string doorKey(const std::string& buildingId, const std::string& doorId);
    static std::string containerKey(const std::string& buildingId,
                                    const std::string& containerId);
    static core::TownDoorState& doorState(core::GameState& state, const std::string& townId,
                                          const std::string& buildingId,
                                          const std::string& doorId);
    static core::TownContainerState& containerState(core::GameState& state,
                                                    const std::string& townId,
                                                    const std::string& buildingId,
                                                    const std::string& containerId);

    // Physically open, broken, or a public door during business hours.
    bool isOpen(const core::GameState& state, const std::string& townId,
                const registry::TownBuildingDefinition& building,
                const registry::TownDoorDefinition& door, int hour) const;
    // Entering this door now would be trespass (private/restricted, or a
    // public building after hours) without a key.
    bool isTrespass(const core::GameState& state, const std::string& townId,
                    const registry::TownBuildingDefinition& building,
                    const registry::TownDoorDefinition& door, int hour) const;

    // method: key, force, blast, silent, knock.
    DoorResult tryOpen(core::GameState& state, const std::string& townId,
                       const registry::TownBuildingDefinition& building,
                       const registry::TownDoorDefinition& door, const std::string& method,
                       core::Character& character, UtilitySkillEngine& utility,
                       NeedsEngine& needs) const;

    // Player concealment while intruding (higher is harder to notice).
    double concealment(const core::GameState& state, const core::Character& character,
                       UtilitySkillEngine& utility) const;
    // One observer NPC's perception score against that concealment.
    double observerPerception(const core::Npc& npc, bool noisy) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
