#pragma once

#include "core/Activity.h"
#include "core/Character.h"
#include "core/Crafting.h"
#include "core/WorldSimulation.h"

#include <unordered_map>

namespace terra::core {

struct ExchangeState {
    int spiritStonesAvailable{0};
    int goldReserve{0};
    long long lastRestockDay{0};
};

struct GameState {
    bool hasCharacter{false};
    // Master Mode games keep their origination flag so sandbox controls remain
    // available in-game and across save/load.
    bool masterMode{false};
    bool verboseCombatLog{false};
    std::string worldTemplateId{"frontier"};
    // Whole-hour clock progress inside the current world day. Training and
    // other timed activities advance this accumulator and roll over into
    // advanceDay when it reaches 24 hours.
    double hoursIntoDay{0.0};
    ActivityState activity;
    std::string currentTownId{"green_river_town"};
    int townLastRestockDay{0};
    // townId -> "buildingId:itemId" -> remaining stock.
    std::unordered_map<std::string, std::unordered_map<std::string, int>> townStock;
    // townId -> exchange reserves.
    std::unordered_map<std::string, ExchangeState> townExchange;
    Character character;
    WorldSimulation world;
    CraftingState crafting;
};

} // namespace terra::core
